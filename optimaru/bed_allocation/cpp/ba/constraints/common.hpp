#ifndef BA_CONSTRAINTS_COMMON_HPP
#define BA_CONSTRAINTS_COMMON_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

#include "ba/model/domain.hpp"
#include "ba/score/score_calculator.hpp"
#include "optimaru/score/constraint_assembly.hpp"
#include "optimaru/score/decomposed_objective.hpp"

namespace ba {

// ---------------------------------------------------------------------------
// Plugin-style constraint components (the school-timetabling pattern)
// ---------------------------------------------------------------------------
// The twelve bed-allocation constraints, one small component each on the
// engine's DecomposedObjective — an optional assembly path NEXT TO the
// monolithic BedAllocationIncrementalScoreCalculator, which stays the tuned
// default fast path.
//
// Unit choice: with the assignment shape the calculator's unit is the VALUE,
// i.e. one assignable value — a real bed, or the "no bed" sentinel
// (BedPlan::noBedValue()); members are the stays currently assigned to it.
// Uninitialized stays (bed == -1) belong to no unit and so contribute
// nothing, exactly like in the monolithic path. The per-bed rules evaluate
// the real beds (detail::RealBeds), unassignedStaysCost the sentinel only;
// that scope is where a literal offset (clip = false) charges a raw 0.
//
// Ten of the twelve rules are a sum of independent per-(stay, value) terms —
// they derive from PerStayConstraint below and only write that one term; the
// ones that read the room are read from one table (PerStayRoomGroup).
// bedConflictCost is a sum over pairs INSIDE one bed, so it is a unit
// constraint with an exact delta. Only mixedGenderRoomCost spans units (its
// pairs share a ROOM, and a room holds several beds), so it is a global. Both
// read the per-night counts of one shared context (NightOccupancy), which
// hears every join and leave itself.
//
// Score levels: the domain scores on hard / medium / soft levels, which it
// folds into the engine's Score as
// `soft = medium * kMediumUnit + soft` (kMediumFold in domain.hpp, registered
// as optimaru::MediumFoldOf<BedPlan>). The decomposed calculator keeps a
// separate medium accumulator and applies that fold itself, so a medium
// component declares optimaru::Level::Medium and a weight in MEDIUM units —
// unassignedStaysCost (weight 1) is the only one. No weight carries the
// 10^9 factor.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/extending.md. The monolithic calculators read the same
// kDefaultWeight constants, so the default assembly scores bit-for-bit like
// ScoreCalculator::score.
//
// Every component requires ScoreCalculator::prepare(plan) to have run (the
// solve() overload and the monolithic path both call it).

using DecomposedCalculator = optimaru::DecomposedObjective<BedPlan>;
using ConstraintAssembly = optimaru::ConstraintAssembly<BedPlan>;
using BaUnitConstraint = optimaru::UnitConstraint<BedPlan>;

namespace detail {

inline void requirePrepared(const BedPlan& plan) {
    if (!plan.prepared) {
        throw std::logic_error(
                "ba constraints require "
                "ScoreCalculator::prepare(plan) first");
    }
}

// Is this value a real bed (rather than the "no bed" sentinel)?
inline bool isRealBed(const BedPlan& plan, int value) {
    return value >= 0 && value < plan.bedCount();
}

// The units a per-bed component EVALUATES: the real beds 0 .. bedCount - 1,
// set at reset (its scoped_units()). The "no bed" sentinel is no bed, so it is
// not one of them. Its cost is 0 either way, so no score changes; what the
// scope decides is where the literal offset formula (clip = false) charges
// shape_cost(0 - offset): every real bed, an empty one included, and never the
// sentinel. constraint_costs() reports the scope as "units", so the Python
// score() charges the same beds.
class RealBeds {
public:
    void reset(const BedPlan& plan) {
        beds_.resize(static_cast<std::size_t>(plan.bedCount()));
        std::iota(beds_.begin(), beds_.end(), 0);
    }
    const std::vector<int>* units() const { return &beds_; }

private:
    std::vector<int> beds_;
};

}  // namespace detail

// ---------------------------------------------------------------------------
// Per-stay unit constraints
// ---------------------------------------------------------------------------
// Shared base of the ten rules whose cost is a sum of independent
// per-(stay, value) terms: the subclass writes `stayCost` only, and both the
// full re-cost and the exact O(1) delta follow from it.
struct PerStayConstraint : BaUnitConstraint {
    using BaUnitConstraint::BaUnitConstraint;

    // The penalty units stay `stayIndex` incurs while assigned to
    // value `unit`, in this constraint's own (unweighted) unit of account.
    virtual double stayCost(const BedPlan& plan, int unit, int stayIndex) const = 0;

    void on_reset(const BedPlan& plan) override { detail::requirePrepared(plan); }
    double cost(const BedPlan& plan, int unit, const std::vector<int>& members) const override {
        double total = 0.0;
        for (int stayIndex : members) total += stayCost(plan, unit, stayIndex);
        return total;
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const BedPlan& plan, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        return stayCost(plan, unit, entity);
    }
};

// Shared base of the per-stay rules that read the bed's ROOM: the "no bed"
// sentinel has none, so they are silent there, and they evaluate the real
// beds only (detail::RealBeds).
struct PerStayRoomConstraint : PerStayConstraint {
    using PerStayConstraint::PerStayConstraint;

    void on_reset(const BedPlan& plan) override {
        PerStayConstraint::on_reset(plan);
        beds_.reset(plan);
    }
    const std::vector<int>* scoped_units() const override { return beds_.units(); }

    // The penalty units stay `stayIndex` incurs in `room` (already resolved
    // from the bed), never called for the sentinel. A function of the
    // problem's facts only: the group below reads it once per reset. Every
    // other way to a cost is final, so a move and a full re-cost always read
    // the same roomCost.
    virtual double roomCost(const BedPlan& plan, int roomIndex, int stayIndex) const = 0;

    // Two or more of these are compiled into one PerStayRoomGroup.
    const char* delta_group_key() const override { return "ba.per-stay-room"; }
    std::unique_ptr<optimaru::UnitConstraintDeltaGroup<BedPlan>> create_delta_group()
            const override;

    double stayCost(const BedPlan& plan, int unit, int stayIndex) const final {
        if (!detail::isRealBed(plan, unit)) return 0.0;
        return roomCost(plan, plan.beds[unit].room, stayIndex);
    }
    double cost(const BedPlan& plan, int unit, const std::vector<int>& members) const final {
        return PerStayConstraint::cost(plan, unit, members);
    }
    double delta_cost(const BedPlan& plan, int unit, const std::vector<int>& members,
                      int entity) const final {
        return PerStayConstraint::delta_cost(plan, unit, members, entity);
    }

private:
    detail::RealBeds beds_;
};

// The per-stay room rules as one delta group: every member's roomCost for
// every (stay, room) is read once per reset into one table, so a join or leave
// reads the members' numbers side by side instead of asking each component
// (equipment lists, department tables). A cost that is not a whole number
// within int32 is asked at the move instead.
class PerStayRoomGroup final : public optimaru::UnitConstraintDeltaGroup<BedPlan> {
public:
    void add(std::size_t index, const BaUnitConstraint& constraint) override {
        indexes_.push_back(index);
        members_.push_back(&dynamic_cast<const PerStayRoomConstraint&>(constraint));
    }
    const std::vector<std::size_t>& indexes() const override { return indexes_; }
    void on_reset(const BedPlan& plan) override {
        detail::requirePrepared(plan);
        roomCount_ = static_cast<int>(plan.rooms.size());
        const std::size_t width = members_.size();
        table_.assign(plan.stays.size() * static_cast<std::size_t>(roomCount_) * width, 0);
        std::size_t at = 0;
        for (int stay = 0; stay < static_cast<int>(plan.stays.size()); ++stay) {
            for (int room = 0; room < roomCount_; ++room) {
                for (const PerStayRoomConstraint* member : members_) {
                    const double raw = member->roomCost(plan, room, stay);
                    const bool kept = raw == std::trunc(raw) && raw > kAskAgain &&
                                      raw <= std::numeric_limits<std::int32_t>::max();
                    table_[at++] = kept ? static_cast<std::int32_t>(raw) : kAskAgain;
                }
            }
        }
    }
    void evaluate(const BedPlan& plan, int unit, const std::vector<int>& /*members*/, int entity,
                  double* deltas) override {
        const std::size_t width = members_.size();
        if (!detail::isRealBed(plan, unit)) {
            for (std::size_t k = 0; k < width; ++k) deltas[indexes_[k]] = 0.0;
            return;
        }
        const int room = plan.beds[unit].room;
        const std::int32_t* row = table_.data() + (static_cast<std::size_t>(entity) *
                                                           static_cast<std::size_t>(roomCount_) +
                                                   static_cast<std::size_t>(room)) *
                                                          width;
        for (std::size_t k = 0; k < width; ++k) {
            deltas[indexes_[k]] = row[k] != kAskAgain ? static_cast<double>(row[k])
                                                      : members_[k]->roomCost(plan, room, entity);
        }
    }

private:
    static constexpr std::int32_t kAskAgain = std::numeric_limits<std::int32_t>::min();
    std::vector<std::size_t> indexes_;
    std::vector<const PerStayRoomConstraint*> members_;
    std::vector<std::int32_t> table_;  // (stay, room) x member
    int roomCount_ = 0;
};

inline std::unique_ptr<optimaru::UnitConstraintDeltaGroup<BedPlan>>
PerStayRoomConstraint::create_delta_group() const {
    return std::make_unique<PerStayRoomGroup>();
}

// ---------------------------------------------------------------------------
// Occupancy per night
// ---------------------------------------------------------------------------
// The shared context of the two pair rules (bedConflictCost,
// mixedGenderRoomCost): per-night occupant counts of every real bed and, per
// gender, of every SAME_GENDER room, kept up from the joins and leaves it
// hears itself, before the constraints. A stay joining a bed meets on each of
// its nights the occupants counted there, so a pair sum moves by O(nights)
// instead of a walk over every occupant of the bed or room (which grows with
// the horizon). It also keeps the mixed-gender pair total.
inline constexpr const char* kNightOccupancyKey = "ba.nights";

class NightOccupancy final : public optimaru::SharedConstraintContext {
public:
    // The context a component bound under kNightOccupancyKey; another type
    // under that key is refused.
    static NightOccupancy& of(optimaru::SharedConstraintContext& context) {
        auto* nights = dynamic_cast<NightOccupancy*>(&context);
        if (nights == nullptr) {
            throw std::logic_error(std::string(kNightOccupancyKey) +
                                   ": the shared context is not a NightOccupancy");
        }
        return *nights;
    }

    // Rebuilt once per calculator reset, from the stays' current beds.
    void resetOnce(const BedPlan& plan) {
        if (resetGeneration_ == generation) return;
        resetGeneration_ = generation;
        plan_ = &plan;
        int minDay = std::numeric_limits<int>::max();
        int maxDay = std::numeric_limits<int>::min();
        for (const Stay& stay : plan.stays) {
            if (stay.departureDay < stay.arrivalDay) continue;
            minDay = std::min(minDay, stay.arrivalDay);
            maxDay = std::max(maxDay, stay.departureDay);
        }
        dayOffset_ = minDay > maxDay ? 0 : minDay;
        dayCount_ = minDay > maxDay ? 0 : maxDay - minDay + 1;
        bedDay_.assign(plan.beds.size() * static_cast<std::size_t>(dayCount_), 0);
        roomDay_.assign(plan.rooms.size() * 2 * static_cast<std::size_t>(dayCount_), 0);
        bedOf_.assign(plan.stays.size(), -1);
        mixedPairs_ = 0;
        for (int stay = 0; stay < static_cast<int>(plan.stays.size()); ++stay) {
            const int bed = plan.stays[stay].bed;
            if (detail::isRealBed(plan, bed)) apply(bed, stay, +1);
        }
    }
    bool hears_member_changes() const override { return true; }
    // A join first takes the stay out of the bed it is counted in, and a
    // leave counts only while the stay is counted in that bed, so the order
    // in which a move's join and leave arrive does not matter.
    void on_member_changed(int unit, int stay, bool joined) override {
        if (!joined) {
            if (bedOf_[stay] == unit) apply(unit, stay, -1);
            return;
        }
        if (bedOf_[stay] >= 0) apply(bedOf_[stay], stay, -1);
        if (detail::isRealBed(*plan_, unit)) apply(unit, stay, +1);
    }

    // The nights `stay` shares with the OTHER stays counted in `bed`.
    std::int64_t othersInBed(int bed, int stay) const {
        const Stay& s = plan_->stays[stay];
        if (s.departureDay < s.arrivalDay) return 0;
        const std::int32_t* days = bedDay_.data() + static_cast<std::size_t>(bed) * dayCount_;
        std::int64_t nights = 0;
        for (int day = s.arrivalDay - dayOffset_; day <= s.departureDay - dayOffset_; ++day)
            nights += days[day];
        return bedOf_[stay] == bed ? nights - s.nightCount() : nights;
    }
    // The summed shared nights of every opposite-gender pair of stays in one
    // SAME_GENDER room.
    std::int64_t mixedPairs() const { return mixedPairs_; }

private:
    void apply(int bed, int stay, int sign) {
        bedOf_[stay] = sign > 0 ? bed : -1;
        const Stay& s = plan_->stays[stay];
        if (s.departureDay < s.arrivalDay) return;
        const int first = s.arrivalDay - dayOffset_;
        const int last = s.departureDay - dayOffset_;
        std::int32_t* bedDays = bedDay_.data() + static_cast<std::size_t>(bed) * dayCount_;
        for (int day = first; day <= last; ++day) bedDays[day] += sign;
        const int room = plan_->beds[bed].room;
        if (plan_->rooms[room].genderLimitation != GenderLimitation::SAME_GENDER) return;
        const int own = s.patientGender == Gender::MALE ? 0 : 1;
        std::int32_t* ownDays =
                roomDay_.data() + (static_cast<std::size_t>(room) * 2 + own) * dayCount_;
        const std::int32_t* otherDays =
                roomDay_.data() + (static_cast<std::size_t>(room) * 2 + (1 - own)) * dayCount_;
        for (int day = first; day <= last; ++day) {
            mixedPairs_ += sign * otherDays[day];
            ownDays[day] += sign;
        }
    }

    const BedPlan* plan_ = nullptr;
    int dayOffset_ = 0;
    int dayCount_ = 0;
    std::vector<std::int32_t> bedDay_;   // bed x day
    std::vector<std::int32_t> roomDay_;  // (room, gender) x day, SAME_GENDER rooms
    std::vector<int> bedOf_;             // per stay, the real bed it is counted in, or -1
    std::int64_t mixedPairs_ = 0;
    std::uint64_t resetGeneration_ = ~std::uint64_t{0};
};

// ---------------------------------------------------------------------------
// Cross-unit global constraints
// ---------------------------------------------------------------------------
// Shared base: the aggregates are kept from joins and leaves alone.
using MemberChangeGlobalConstraint = optimaru::MemberChangeGlobalConstraint<BedPlan>;

}  // namespace ba

#endif  // BA_CONSTRAINTS_COMMON_HPP
