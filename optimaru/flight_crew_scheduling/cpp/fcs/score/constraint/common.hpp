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

// Bases of the six constraints. A unit is an employee and its members are the assignments they
// hold; every constraint is a function of one employee's itinerary, so there are no globals. Two
// judge each assignment alone (PerAssignmentConstraint). The other four read the itinerary through
// ScoreCalculator::itineraryStats, as the full recompute does, and share one walk of it
// (Itineraries).
//
// Every component needs ScoreCalculator::prepare(schedule) to have run.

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

// Prices all constraints of the two bases below in one call per join or leave. A new component on
// either base joins it by itself.
class FcsDeltaGroup final : public optimaru::UnitConstraintDeltaGroup<FlightCrewSchedule> {
public:
    static constexpr const char* kKey = "fcs.assignment_deltas";

    void add(std::size_t index, const FcsUnitConstraint& constraint) override;
    const std::vector<std::size_t>& indexes() const override { return indexes_; }
    // Counts of assignments and of pairs.
    bool has_integral_raw_deltas() const override { return true; }
    // Looks up once per solve which assignments break which per-assignment constraint with which
    // employee; the moves read the table.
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

// A constraint that judges one (assignment, employee) pair on its own. The subclass writes
// `violated`; the cost and the exact O(1) delta follow.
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

// Every employee's legs in itinerary order, with their ItineraryStats. The constraints that read an
// itinerary share it, so a join or leave walks the changed itinerary once. It hears the change
// before they do.
class Itineraries final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "fcs.itineraries";

    void reset_once(const FlightCrewSchedule& schedule) {
        if (!claim_reset()) return;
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
        // The employee's last change undone, as after every rejected move: the stats are known.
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

    // What `entity` adds to `unit`'s stats, given the other assignments there. Kept for the last
    // change, which is what the objective asks about; computed from the itinerary otherwise.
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

    // The place of `leg`, searched from the end.
    static std::size_t placeFor(const std::vector<Leg>& itinerary, const Leg& leg) {
        std::size_t place = itinerary.size();
        while (place > 0 && leg < itinerary[place - 1]) --place;
        return place;
    }
    // The place of the assignment; the size when it is not there.
    static std::size_t placeOf(const std::vector<Leg>& itinerary, int entity) {
        std::size_t place = 0;
        while (place < itinerary.size() && itinerary[place].assignment != entity) ++place;
        return place;
    }
    // Shifted by hand: an itinerary holds a few legs, too few for a memmove call.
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

// A constraint on one employee's whole itinerary; the subclass names its count, a member of
// ItineraryStats. cost() sorts the unit's members and walks them, delta_cost() reads the shared
// Itineraries.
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
        itineraries_->reset_once(schedule);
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
    // Scratch list of cost(). One instance serves one solve.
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
