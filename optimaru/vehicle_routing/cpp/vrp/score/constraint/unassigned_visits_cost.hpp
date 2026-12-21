#ifndef VRP_SCORE_CONSTRAINT_UNASSIGNED_VISITS_COST_HPP
#define VRP_SCORE_CONSTRAINT_UNASSIGNED_VISITS_COST_HPP

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// Medium, weight 1 (medium units): unassignedVisitsCost -- the per-visit
// penalty of every visit left in no route (by default its service duration
// in whole minutes; see Visit::unassignedPenalty). Raw cost (global) = the
// summed penalty minutes of the unrouted visits -- penalty minutes, not a
// count; 0 = every visit is routed (or every unrouted one carries penalty 0).
//
// Global because an unrouted visit belongs to no unit. It keeps the routed
// penalty per vehicle, so a touched route costs O(its visits) and the total is
// one subtraction; the same per-vehicle table plus the shared penalty sums
// answer the engine's move previews in O(pieces), which is what lets the
// whole default assembly serve them without writing a candidate route out.
//
// The domain folds the medium level into the engine's soft level as
// `medium * kMediumUnit` (kMediumFold in domain.hpp); the fold lives in the
// calculator, not in this weight. hard() gives 1 hard per penalty minute,
// soft() 1 soft per penalty minute, and an explicit weight stays in medium
// units.
struct UnassignedVisitsCost final : detail::SummedGlobalConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit UnassignedVisitsCost(double weight = kDefaultWeight)
        : SummedGlobalConstraint("unassignedVisitsCost", weight, kDefaultLevel) {}

    void resetWithSums(const VehicleRoutePlan& plan,
                       const std::vector<std::vector<int>>& members_per_unit) override {
        totalPenalty_ = 0;
        for (const Visit& visit : plan.visits) totalPenalty_ += visit.unassignedPenalty();
        routedPerVehicle_.assign(members_per_unit.size(), 0);
        routedPenalty_ = 0;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            if (detail::isPool(plan, static_cast<int>(unit))) continue;
            routedPerVehicle_[unit] = penaltyOf(plan, members_per_unit[unit]);
            routedPenalty_ += routedPerVehicle_[unit];
        }
    }

    void on_unit_changed(const VehicleRoutePlan& plan, int unit,
                         const std::vector<int>& members) override {
        // A visit sitting in the pool is unrouted, exactly like one in no list
        // at all, so the pool's own contents never count as routed.
        if (detail::isPool(plan, unit)) return;
        const std::int64_t routed = penaltyOf(plan, members);
        routedPenalty_ += routed - routedPerVehicle_[unit];
        routedPerVehicle_[unit] = routed;
    }

    double cost() const override { return static_cast<double>(totalPenalty_ - routedPenalty_); }

    // The cost is the total penalty minus every vehicle's routed penalty, so a
    // preview reads the candidate routes' routed penalties from the pass the
    // shared sums make over them anyway (GlobalConstraint::preview_part_term).
    int preview_part_term() const override { return detail::RouteSumsContext::kRoutedPenaltyTerm; }
    double preview_part_factor() const override { return -1.0; }
    const std::int64_t* preview_unit_parts() const override { return routedPerVehicle_.data(); }

    // Preview contract: the routed penalty with each previewed vehicle's
    // candidate members in place of its current ones. O(touched visits).
    bool supports_preview() const override { return true; }
    double preview_cost(const VehicleRoutePlan& plan, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        std::int64_t routed = routedPenalty_;
        for (int i = 0; i < count; ++i) {
            if (detail::isPool(plan, changes[i].unit)) continue;
            routed += penaltyOf(plan, *changes[i].members) -
                      routedPerVehicle_[static_cast<std::size_t>(changes[i].unit)];
        }
        return static_cast<double>(totalPenalty_ - routed);
    }
    // The same from the shared penalty sums, O(pieces).
    bool piecewise_preview_cost(const VehicleRoutePlan& plan,
                                const optimaru::PreviewedUnit* changes, int count,
                                double& out) const override {
        std::int64_t routed = routedPenalty_;
        for (int i = 0; i < count; ++i) {
            if (detail::isPool(plan, changes[i].unit)) continue;
            const std::int64_t penalty = sums_->routedPenalty(changes[i].unit, changes[i].pieces,
                                                              changes[i].piece_count);
            routed += penalty - routedPerVehicle_[static_cast<std::size_t>(changes[i].unit)];
        }
        out = static_cast<double>(totalPenalty_ - routed);
        return true;
    }

private:
    static std::int64_t penaltyOf(const VehicleRoutePlan& plan, const std::vector<int>& members) {
        std::int64_t penalty = 0;
        for (int visitIndex : members) penalty += plan.visits[visitIndex].unassignedPenalty();
        return penalty;
    }

    std::int64_t totalPenalty_ = 0;
    std::int64_t routedPenalty_ = 0;
    std::vector<std::int64_t> routedPerVehicle_;
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_UNASSIGNED_VISITS_COST_HPP
