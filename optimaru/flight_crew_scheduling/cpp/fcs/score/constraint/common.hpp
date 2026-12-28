#ifndef FCS_SCORE_CONSTRAINT_COMMON_HPP
#define FCS_SCORE_CONSTRAINT_COMMON_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "fcs/model/domain.hpp"
#include "fcs/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/constraint/context_global.hpp"

namespace fcs {

// ---------------------------------------------------------------------------
// Plugin-style constraint components (the school-timetabling pattern)
// ---------------------------------------------------------------------------
// The six flight-crew-scheduling constraints, one small component each
// on the engine's DecomposedObjective. Every solve scores on an assembly of
// them: the default one (defaultConstraints()) or the caller's picks.
//
// Unit choice: with the assignment shape the calculator's unit is the VALUE,
// i.e. one employee; members are the flight assignments they hold. This
// domain decomposes unusually cleanly — every single constraint is a function
// of ONE employee's itinerary, so all six are UnitConstraints and there is no
// GlobalConstraint at all.
//
// Two of them are per-assignment terms (PerAssignmentConstraint below) with an
// exact O(1) delta. The other four read the itinerary as a whole and go
// through ScoreCalculator::itineraryStats, the very function the full
// recompute uses — that is what keeps the "consecutive departure" and
// "earliest/latest departure, ties included" semantics identical rather than
// re-derived. They share one context, Itineraries, which keeps every
// employee's assignments sorted and walks a changed itinerary once for all
// four, so each of them answers with an exact delta too.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md. The full recompute reads the same
// kDefaultWeight constants, so the default assembly scores bit-for-bit like
// ScoreCalculator::score. The defaults are 100 / 10 / 1 / 10 / 1'000 / 1'000.
// Every constraint is flippable (hard <-> soft); there is no medium level, no
// reward and no structural rule in this domain.
//
// Every component requires ScoreCalculator::prepare(schedule) to have run
// (both solve() overloads call it).

using DecomposedCalculator = optimaru::DecomposedObjective<FlightCrewSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<FlightCrewSchedule>;
using FcsUnitConstraint = optimaru::UnitConstraint<FlightCrewSchedule>;
using FcsGlobalConstraint = optimaru::GlobalConstraint<FlightCrewSchedule>;

namespace detail {

inline void requirePrepared(const FlightCrewSchedule& schedule) {
    if (!schedule.prepared) {
        throw std::logic_error(
                "fcs constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

}  // namespace detail

struct PerAssignmentConstraint;
struct ItineraryConstraint;

// Prices every constraint of the two bases below in one call per join or
// leave: a compiled delta group (optimaru::UnitConstraintDeltaGroup), which the
// objective builds from the constraints an assembly holds. A new component
// on either base joins it by itself.
class FcsDeltaGroup final : public optimaru::UnitConstraintDeltaGroup<FlightCrewSchedule> {
public:
    static constexpr const char* kKey = "fcs.assignment_deltas";

    void add(std::size_t index, const FcsUnitConstraint& constraint) override;
    const std::vector<std::size_t>& indexes() const override { return indexes_; }
    // Counts of assignments and of pairs.
    bool has_integral_raw_deltas() const override { return true; }
    // Whether an assignment breaks a per-assignment constraint with an employee
    // is a fact of the problem: a reset (the start of a solve) looks all of
    // them up, and the moves read the table.
    void on_reset(const FlightCrewSchedule& schedule) override;
    void evaluate(const FlightCrewSchedule& schedule, int unit, const std::vector<int>& members,
                  int entity, double* deltas) override;

private:
    std::vector<std::size_t> indexes_;
    std::vector<std::pair<std::size_t, const PerAssignmentConstraint*>> perAssignment_;
    std::vector<std::pair<std::size_t, const ItineraryConstraint*>> itinerary_;
    std::size_t employees_ = 0;
    std::vector<char> violated_;  // (assignment, employee) x per-assignment constraint
};

// ---------------------------------------------------------------------------
// Per-assignment unit constraints
// ---------------------------------------------------------------------------
// Shared base of the two rules that judge one (assignment, employee) pairing
// on its own: the subclass writes `violated` only, and both the full re-cost
// and the exact O(1) delta follow from it.
struct PerAssignmentConstraint : FcsUnitConstraint {
    using FcsUnitConstraint::FcsUnitConstraint;

    virtual bool violated(const FlightCrewSchedule& schedule, int assignmentIndex,
                          int employeeIndex) const = 0;

    void on_reset(const FlightCrewSchedule& schedule) override {
        detail::requirePrepared(schedule);
    }
    double cost(const FlightCrewSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        std::int64_t violations = 0;
        for (int assignmentIndex : members)
            violations += violated(schedule, assignmentIndex, unit) ? 1 : 0;
        return static_cast<double>(violations);
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const FlightCrewSchedule& schedule, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return violated(schedule, entity, unit) ? 1.0 : 0.0;
    }
    const char* delta_group_key() const override { return FcsDeltaGroup::kKey; }
    std::unique_ptr<optimaru::UnitConstraintDeltaGroup<FlightCrewSchedule>> create_delta_group()
            const override {
        return std::make_unique<FcsDeltaGroup>();
    }
};

// Every employee's legs in itinerary order, with their ItineraryStats: one
// walk of the changed itinerary per join or leave, shared by the constraints
// that read it. It hears the change before they do.
class Itineraries final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "fcs.itineraries";

    void resetOnce(const FlightCrewSchedule& schedule) {
        if (!claimReset()) return;
        const std::size_t employees = schedule.employees.size();
        home_.resize(employees);
        for (std::size_t e = 0; e < employees; ++e) home_[e] = schedule.employees[e].homeAirport;
        legs_.clear();
        sorted_.assign(employees, {});
        for (std::size_t i = 0; i < schedule.flightAssignments.size(); ++i) {
            legs_.push_back(ScoreCalculator::legOf(schedule, static_cast<int>(i)));
            const int employee = schedule.flightAssignments[i].employee;
            if (employee >= 0) sorted_[static_cast<std::size_t>(employee)].push_back(legs_.back());
        }
        stats_.resize(employees);
        for (std::size_t e = 0; e < employees; ++e) {
            std::sort(sorted_[e].begin(), sorted_[e].end());
            stats_[e] = ScoreCalculator::itineraryStats(home_[e], sorted_[e]);
        }
        last_.assign(employees, {});
    }

    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int entity, bool joined) override {
        const auto employee = static_cast<std::size_t>(unit);
        std::vector<Leg>& itinerary = sorted_[employee];
        ItineraryStats& stats = stats_[employee];
        LastChange& last = last_[employee];
        const Leg& leg = legs_[static_cast<std::size_t>(entity)];
        // Undoing the employee's last change, as every rejected move does,
        // returns to an itinerary whose stats are known.
        if (last.entity == entity && last.joined != joined) {
            if (joined) {
                insertAt(itinerary, last.place, leg);
            } else {
                removeAt(itinerary, last.place);
            }
            std::swap(stats, last.before);
            last.joined = joined;
            return;
        }
        last.before = stats;
        last.entity = entity;
        last.joined = joined;
        if (joined) {
            last.place = placeFor(itinerary, leg);
            insertAt(itinerary, last.place, leg);
        } else {
            last.place = placeOf(itinerary, entity);
            removeAt(itinerary, last.place);
        }
        stats = ScoreCalculator::itineraryStats(home_[employee], itinerary);
        last.marginal = joined ? difference(stats, last.before) : difference(last.before, stats);
    }

    // What `entity` adds to `unit`'s stats given the other assignments there.
    // The objective asks right after the change that moved it, which is kept;
    // any other question is worked out from the itinerary.
    ItineraryStats marginal(int unit, int entity) const {
        const auto employee = static_cast<std::size_t>(unit);
        if (last_[employee].entity == entity) return last_[employee].marginal;
        std::vector<Leg> legs = sorted_[employee];
        const Leg& leg = legs_[static_cast<std::size_t>(entity)];
        const std::size_t held = placeOf(legs, entity);  // the size: priced as a join
        if (held < legs.size()) removeAt(legs, held);
        const ItineraryStats without = ScoreCalculator::itineraryStats(home_[employee], legs);
        insertAt(legs, placeFor(legs, leg), leg);
        return difference(ScoreCalculator::itineraryStats(home_[employee], legs), without);
    }

private:
    // The last change of one employee's itinerary.
    struct LastChange {
        int entity = -1;  // the assignment, -1 = none since the reset
        bool joined = false;
        std::size_t place = 0;    // where it stood, or stands
        ItineraryStats before;    // the stats before the change
        ItineraryStats marginal;  // what the assignment adds to the others
    };

    // Where `leg` belongs, looked for from the end.
    static std::size_t placeFor(const std::vector<Leg>& itinerary, const Leg& leg) {
        std::size_t place = itinerary.size();
        while (place > 0 && leg < itinerary[place - 1]) --place;
        return place;
    }
    // Where the assignment stands; the size when it is not there.
    static std::size_t placeOf(const std::vector<Leg>& itinerary, int entity) {
        std::size_t place = 0;
        while (place < itinerary.size() && itinerary[place].assignment != entity) ++place;
        return place;
    }
    // Written out: an itinerary holds a few legs, too few for a memmove call.
    static void insertAt(std::vector<Leg>& itinerary, std::size_t place, const Leg& leg) {
        itinerary.push_back(leg);
        for (std::size_t i = itinerary.size() - 1; i > place; --i) itinerary[i] = itinerary[i - 1];
        itinerary[place] = leg;
    }
    static void removeAt(std::vector<Leg>& itinerary, std::size_t place) {
        for (std::size_t i = place; i + 1 < itinerary.size(); ++i) itinerary[i] = itinerary[i + 1];
        itinerary.pop_back();
    }
    static ItineraryStats difference(const ItineraryStats& a, const ItineraryStats& b) {
        ItineraryStats d;
        d.conflictPairs = a.conflictPairs - b.conflictPairs;
        d.transferMismatches = a.transferMismatches - b.transferMismatches;
        d.firstNotHome = a.firstNotHome - b.firstNotHome;
        d.lastNotHome = a.lastNotHome - b.lastNotHome;
        return d;
    }

    std::vector<int> home_;                 // per employee: the home airport
    std::vector<Leg> legs_;                 // per assignment
    std::vector<std::vector<Leg>> sorted_;  // per employee, in itinerary order
    std::vector<ItineraryStats> stats_;     // per employee, of sorted_
    std::vector<LastChange> last_;          // per employee
};

// ---------------------------------------------------------------------------
// Whole-itinerary unit constraints
// ---------------------------------------------------------------------------
// Shared base of the four rules that read one employee's itinerary as a
// whole. Both forms go through ScoreCalculator::itineraryStats, the function
// the full recompute uses, so the subtle tie-handling of "consecutive
// departures" and "earliest / latest departure" stays defined in exactly one
// place: cost() sorts the unit's members and walks them, delta_cost() reads
// what the shared Itineraries context found when the assignment joined or
// left. The subclass names its count, a member of ItineraryStats.
struct ItineraryConstraint : FcsUnitConstraint {
    using Count = std::int64_t ItineraryStats::*;
    ItineraryConstraint(const char* name, double weight, optimaru::Level level, Count count)
        : FcsUnitConstraint(name, weight, level), count(count) {}
    // Not copyable: a copy would share the bound context.
    ItineraryConstraint(const ItineraryConstraint&) = delete;
    ItineraryConstraint& operator=(const ItineraryConstraint&) = delete;

    const Count count;  // the member of ItineraryStats this constraint charges

    const char* shared_context_key() const override { return Itineraries::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<Itineraries>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        itineraries_ = &optimaru::shared_context_as<Itineraries>(context);
    }

    void on_reset(const FlightCrewSchedule& schedule) override {
        detail::requirePrepared(schedule);
        itineraries_->resetOnce(schedule);
    }
    double cost(const FlightCrewSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        legs_.clear();
        for (int assignment : members)
            legs_.push_back(ScoreCalculator::legOf(schedule, assignment));
        std::sort(legs_.begin(), legs_.end());
        return static_cast<double>(
                ScoreCalculator::itineraryStats(schedule.employees[unit].homeAirport, legs_).*
                count);
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const FlightCrewSchedule& /*schedule*/, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return static_cast<double>(itineraries_->marginal(unit, entity).*count);
    }
    const char* delta_group_key() const override { return FcsDeltaGroup::kKey; }
    std::unique_ptr<optimaru::UnitConstraintDeltaGroup<FlightCrewSchedule>> create_delta_group()
            const override {
        return std::make_unique<FcsDeltaGroup>();
    }

    const Itineraries& itineraries() const { return *itineraries_; }

private:
    Itineraries* itineraries_ = nullptr;
    // Scratch list of the unit's legs, reused across calls (cost() is const by
    // contract; the calculator drives one solve per instance).
    mutable std::vector<Leg> legs_;
};

inline void FcsDeltaGroup::add(std::size_t index, const FcsUnitConstraint& constraint) {
    if (const auto* itinerary = dynamic_cast<const ItineraryConstraint*>(&constraint)) {
        itinerary_.push_back({index, itinerary});
    } else if (const auto* single = dynamic_cast<const PerAssignmentConstraint*>(&constraint)) {
        perAssignment_.push_back({index, single});
    } else {
        throw std::logic_error(constraint.name +
                               ": the group fcs.assignment_deltas takes constraints on "
                               "PerAssignmentConstraint or ItineraryConstraint only");
    }
    indexes_.push_back(index);
}

inline void FcsDeltaGroup::on_reset(const FlightCrewSchedule& schedule) {
    employees_ = schedule.employees.size();
    violated_.clear();
    violated_.reserve(schedule.flightAssignments.size() * employees_ * perAssignment_.size());
    for (std::size_t a = 0; a < schedule.flightAssignments.size(); ++a) {
        for (std::size_t e = 0; e < employees_; ++e) {
            for (const auto& [index, constraint] : perAssignment_) {
                violated_.push_back(
                        constraint->violated(schedule, static_cast<int>(a), static_cast<int>(e)));
            }
        }
    }
}

inline void FcsDeltaGroup::evaluate(const FlightCrewSchedule& /*schedule*/, int unit,
                                    const std::vector<int>& /*members*/, int entity,
                                    double* deltas) {
    const char* violated = violated_.data() + (static_cast<std::size_t>(entity) * employees_ +
                                               static_cast<std::size_t>(unit)) *
                                                      perAssignment_.size();
    for (std::size_t k = 0; k < perAssignment_.size(); ++k) {
        deltas[perAssignment_[k].first] = violated[k];
    }
    if (itinerary_.empty()) return;
    const ItineraryStats marginal = itinerary_.front().second->itineraries().marginal(unit, entity);
    for (const auto& [index, constraint] : itinerary_) {
        deltas[index] = static_cast<double>(marginal.*(constraint->count));
    }
}

}  // namespace fcs

#endif  // FCS_SCORE_CONSTRAINT_COMMON_HPP
