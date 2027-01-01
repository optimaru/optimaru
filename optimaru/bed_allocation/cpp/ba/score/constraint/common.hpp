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

// Bases of the twelve constraints. A unit is a value a stay can have, a bed or "no bed"
// (BedPlan::noBedValue()), and its members are the stays on it; an unassigned stay (bed == -1) is
// in no unit and costs nothing.
//
// Ten constraints are a sum over single stays (PerStayConstraint). bedConflictCost sums over the
// pairs in one bed. mixedGenderRoomCost pairs stays of one room, which has several beds, so it is a
// global. Both read NightOccupancy.
//
// Every component needs ScoreCalculator::prepare(plan) to have run. The weight of a medium
// constraint is in medium units: the calculator applies the 10^9 of kMediumFold.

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

// A bed, as opposed to "no bed" or unassigned.
inline bool isRealBed(const BedPlan& plan, int value) {
    return value >= 0 && value < plan.bedCount();
}

// The units a per-bed constraint evaluates: the beds, without "no bed". Its cost there is 0 anyway,
// but a literal offset (clip = false) charges every evaluated unit, empty beds included.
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

// A cost that is a sum over the stays of a unit. The subclass writes `stayCost`; the cost and the
// exact O(1) delta follow.
struct PerStayConstraint : BaUnitConstraint {
    using BaUnitConstraint::BaUnitConstraint;

    // What stay `stayIndex` costs while it is on `unit`, before the weight.
    virtual double stayCost(const BedPlan& plan, int unit, int stayIndex) const = 0;

    void on_reset(const BedPlan& plan) override { detail::requirePrepared(plan); }
    double cost(const BedPlan& plan, int unit, const std::vector<int>& members) const override {
        double total = 0.0;
        for (int stayIndex : members) total += stayCost(plan, unit, stayIndex);
        return total;
    }
    // A fact of the problem per stay, so the engine keeps these constraints in one table.
    bool sums_member_facts() const override { return true; }
    double delta_cost(const BedPlan& plan, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        return stayCost(plan, unit, entity);
    }
};

// A per-stay cost that depends on the room of the bed. Evaluates the beds only.
struct PerStayRoomConstraint : PerStayConstraint {
    using PerStayConstraint::PerStayConstraint;

    void on_reset(const BedPlan& plan) override {
        PerStayConstraint::on_reset(plan);
        beds_.reset(plan);
    }
    const std::vector<int>* scoped_units() const override { return beds_.units(); }

    // What stay `stayIndex` costs in the room, before the weight. It may read facts of the problem
    // only, because the engine reads it once per solve. The other ways to a cost are final, so a
    // move and a full recompute read the same numbers.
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

// Occupants per night of every bed and, per gender, of every SAME_GENDER room, plus the total of
// the mixed-gender pairs. bedConflictCost and mixedGenderRoomCost share it. It follows joins and
// leaves before the constraints do. A stay that joins a bed meets the occupants counted on its
// nights, so a pair sum changes in O(nights) instead of a walk over all stays of the bed.
class NightOccupancy final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "ba.nights";

    // Built once per calculator reset, from the current beds.
    void reset_once(const BedPlan& plan) {
        detail::requirePrepared(plan);
        if (!claim_reset()) return;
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
    // A join first takes the stay out of the bed it is counted in, and a leave counts only while
    // the stay is counted there, so a move's join and leave may arrive in either order.
    void on_member_changed(int unit, int stay, bool joined) override {
        if (!joined) {
            if (bedOf_[stay] == unit) apply(unit, stay, -1);
            return;
        }
        if (bedOf_[stay] >= 0) apply(bedOf_[stay], stay, -1);
        if (detail::isRealBed(*plan_, unit)) apply(unit, stay, +1);
    }

    // The nights `stay` shares with the other stays of `bed`.
    std::int64_t othersInBed(int bed, int stay) const {
        const Nights& s = nights_[stay];
        const std::int64_t shared = beds_.sum(bed, s.first, s.end);
        return bedOf_[stay] == bed ? shared - (s.end - s.first) : shared;
    }
    // Shared nights over every mixed-gender pair in one SAME_GENDER room.
    std::int64_t mixedPairs() const { return mixedPairs_; }

    // The change of bedConflictCost of `bed` if the stays of `batch` leave and join it: each
    // against the others there now, then every pair of the batch corrected.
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
    // mixedPairs() after these moves.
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
                // Each of the two was counted against where the other is now.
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
    // The days [first, end) a stay occupies (none when it departs before it arrives) and its
    // gender's row in a room.
    struct Nights {
        int first;
        int end;
        int gender;
    };
    std::int64_t sameNights(int a, int b) const {
        return std::max(0, std::min(nights_[a].end, nights_[b].end) -
                                   std::max(nights_[a].first, nights_[b].first));
    }
    // The SAME_GENDER room of a bed, or -1 (another room, "no bed", unassigned).
    int sharedRoomOf(int value) const {
        return value >= 0 && value < static_cast<int>(sharedRoomOfBed_.size())
                       ? sharedRoomOfBed_[value]
                       : -1;
    }
    // The nights `stay` shares with the other gender in `room`.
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

using MemberChangeGlobalConstraint = optimaru::MemberChangeGlobalConstraint<BedPlan>;

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_COMMON_HPP
