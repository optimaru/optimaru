#ifndef PDP_SCORE_CONSTRAINT_PICKUP_BEFORE_DROPOFF_COST_HPP
#define PDP_SCORE_CONSTRAINT_PICKUP_BEFORE_DROPOFF_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Requests whose dropoff comes before the pickup on the same route. One total: their number. Two
// stops on different vehicles are sameVehicleCost.
struct PickupBeforeDropoffCost final : RequestCouplingConstraint {
    static constexpr double kDefaultWeight = static_cast<double>(ScoreCalculator::kCouplingPenalty);
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit PickupBeforeDropoffCost(double weight = kDefaultWeight)
        : RequestCouplingConstraint("pickupBeforeDropoffCost", weight, kDefaultLevel) {}
    std::int64_t requestCost(const PdpRoutePlan& /*plan*/, const Delivery& /*delivery*/,
                             int pickupUnit, int pickupPosition, int dropoffUnit,
                             int dropoffPosition) const override {
        if (pickupUnit < 0 || dropoffUnit < 0 || pickupUnit != dropoffUnit) return 0;
        return pickupPosition > dropoffPosition ? 1 : 0;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_PICKUP_BEFORE_DROPOFF_COST_HPP
