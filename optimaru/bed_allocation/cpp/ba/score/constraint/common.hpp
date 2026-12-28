#ifndef BA_SCORE_CONSTRAINT_COMMON_HPP
#define BA_SCORE_CONSTRAINT_COMMON_HPP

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
#include "ba/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/constraint/occupancy_grid.hpp"

namespace ba {

// ---------------------------------------------------------------------------
// Plugin-style constraint components (the school-timetabling pattern)
// ---------------------------------------------------------------------------
// The twelve bed-allocation constraints, one small component each on the
// engine's DecomposedObjective, which every solve searches on. All of them
// price a change, or several at once, before it is made
// (supports_change_preview, supports_batch_preview).
//
// Unit choice: with the assignment shape the calculator's unit is the VALUE,
// i.e. one assignable value — a real bed, or the "no bed" sentinel
// (BedPlan::noBedValue()); members are the stays currently assigned to it.
// Uninitialized stays (bed == -1) belong to no unit and so contribute
// nothing, exactly like in the full recompute. The per-bed rules evaluate
// the real beds (detail::RealBeds), unassignedStaysCost the sentinel only;
// that scope is where a literal offset (clip = false) charges a raw 0.
//
// Ten of the twelve rules are a sum of independent per-(stay, value) terms —
// they derive from PerStayConstraint below and only write that one term; the
// engine reads all ten from one table (UnitConstraint::sums_member_facts).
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
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md. The full recompute reads the same
// kDefaultWeight constants, so the default assembly scores bit-for-bit like
// ScoreCalculator::score.
//
// Every component requires ScoreCalculator::prepare(plan) to have run (every
// solve and constraint_costs() call it).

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
    // One term per stay, a fact of the problem: the engine keeps these
    // constraints in one table (UnitConstraint::sums_member_facts).
    bool sums_member_facts() const override { return true; }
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
    // problem's facts only: the engine reads it once per solve. Every
    // other way to a cost is final, so a move and a full re-cost always read
    // the same roomCost.
    virtual double roomCost(const BedPlan& plan, int roomIndex, int stayIndex) const = 0;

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
class NightOccupancy final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "ba.nights";

    // Rebuilt once per calculator reset, from the stays' current beds.
    void resetOnce(const BedPlan& plan) {
        detail::requirePrepared(plan);
        if (!claimReset()) return;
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
        beds_.reset(static_cast<int>(plan.beds.size()), dayCount_);
        roomGenders_.reset(static_cast<int>(plan.rooms.size()) * 2, dayCount_);
        nights_.clear();
        for (const Stay& stay : plan.stays) {
            const bool any = stay.departureDay >= stay.arrivalDay;
            nights_.push_back({any ? stay.arrivalDay - dayOffset_ : 0,
                               any ? stay.departureDay - dayOffset_ + 1 : 0,
                               stay.patientGender == Gender::MALE ? 0 : 1});
        }
        sharedRoomOfBed_.clear();
        for (const Bed& bed : plan.beds) {
            const bool shared =
                    plan.rooms[bed.room].genderLimitation == GenderLimitation::SAME_GENDER;
            sharedRoomOfBed_.push_back(shared ? bed.room : -1);
        }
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
        const Nights& s = nights_[stay];
        const std::int64_t shared = beds_.sum(bed, s.first, s.end);
        return bedOf_[stay] == bed ? shared - (s.end - s.first) : shared;
    }
    // The summed shared nights of every opposite-gender pair of stays in one
    // SAME_GENDER room.
    std::int64_t mixedPairs() const { return mixedPairs_; }

    // --- Changes that have not been made (previews) ---
    // What bedConflictCost of `bed` changes by when the stays of `batch` leave
    // and join it: each against the others counted there now, then every pair
    // of the batch put right.
    std::int64_t bedNightsChange(int bed, const optimaru::UnitBatch& batch) const {
        std::int64_t change = 0;
        for (int i = 0; i < batch.left_count; ++i) {
            change -= othersInBed(bed, batch.left[i]);
            for (int j = 0; j < i; ++j) change += sameNights(batch.left[i], batch.left[j]);
        }
        for (int i = 0; i < batch.joined_count; ++i) {
            change += othersInBed(bed, batch.joined[i]);
            for (int j = 0; j < batch.left_count; ++j)
                change -= sameNights(batch.joined[i], batch.left[j]);
            for (int j = 0; j < i; ++j) change += sameNights(batch.joined[i], batch.joined[j]);
        }
        return change;
    }
    // mixedPairs() once the stays have moved.
    std::int64_t mixedPairsAfter(const optimaru::EntityMove* moves, int count) const {
        std::int64_t pairs = mixedPairs_;
        for (int i = 0; i < count; ++i) {
            const optimaru::EntityMove& a = moves[i];
            const int from = sharedRoomOf(a.from_unit);
            const int to = sharedRoomOf(a.to_unit);
            pairs += partnersIn(to, a.entity) - partnersIn(from, a.entity);
            for (int j = 0; j < i; ++j) {
                const optimaru::EntityMove& b = moves[j];
                if (nights_[a.entity].gender == nights_[b.entity].gender) continue;
                // The two were each counted against where the other is now.
                const int bFrom = sharedRoomOf(b.from_unit);
                const int bTo = sharedRoomOf(b.to_unit);
                const int together = (to >= 0 && to == bTo) + (from >= 0 && from == bFrom) -
                                     (to >= 0 && to == bFrom) - (bTo >= 0 && bTo == from);
                if (together != 0) pairs += together * sameNights(a.entity, b.entity);
            }
        }
        return pairs;
    }

private:
    // What the grids need of a stay: the days [first, end) it occupies, none
    // when it departs before it arrives, and the row of its gender in a room.
    struct Nights {
        int first;
        int end;
        int gender;
    };
    std::int64_t sameNights(int a, int b) const {
        return std::max(0, std::min(nights_[a].end, nights_[b].end) -
                                   std::max(nights_[a].first, nights_[b].first));
    }
    // The SAME_GENDER room of a bed, or -1 (another room, no bed, unassigned).
    int sharedRoomOf(int value) const {
        return value >= 0 && value < static_cast<int>(sharedRoomOfBed_.size())
                       ? sharedRoomOfBed_[value]
                       : -1;
    }
    // The nights `stay` shares with the opposite-gender stays counted in `room`.
    std::int64_t partnersIn(int room, int stay) const {
        const Nights& s = nights_[stay];
        return room < 0 ? 0 : roomGenders_.sum(room * 2 + 1 - s.gender, s.first, s.end);
    }

    void apply(int bed, int stay, int sign) {
        bedOf_[stay] = sign > 0 ? bed : -1;
        const Nights& s = nights_[stay];
        if (s.first == s.end) return;
        if (sign > 0) {
            beds_.join(bed, s.first, s.end);
        } else {
            beds_.leave(bed, s.first, s.end);
        }
        const int room = sharedRoomOfBed_[bed];
        if (room < 0) return;
        mixedPairs_ += sign * partnersIn(room, stay);
        if (sign > 0) {
            roomGenders_.join(room * 2 + s.gender, s.first, s.end);
        } else {
            roomGenders_.leave(room * 2 + s.gender, s.first, s.end);
        }
    }

    const BedPlan* plan_ = nullptr;
    int dayOffset_ = 0;
    int dayCount_ = 0;
    optimaru::OccupancyGrid beds_;         // bed x day
    optimaru::OccupancyGrid roomGenders_;  // (room, gender) x day, SAME_GENDER rooms
    std::vector<Nights> nights_;           // per stay
    std::vector<int> sharedRoomOfBed_;     // per bed: its SAME_GENDER room, or -1
    std::vector<int> bedOf_;               // per stay, the real bed it is counted in, or -1
    std::int64_t mixedPairs_ = 0;
};

// ---------------------------------------------------------------------------
// Cross-unit global constraints
// ---------------------------------------------------------------------------
// Shared base: the aggregates are kept from joins and leaves alone.
using MemberChangeGlobalConstraint = optimaru::MemberChangeGlobalConstraint<BedPlan>;

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_COMMON_HPP
