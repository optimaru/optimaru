#ifndef PDP_SCORE_CONSTRAINT_SAME_VEHICLE_COST_HPP
#define PDP_SCORE_CONSTRAINT_SAME_VEHICLE_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Requests whose pickup and dropoff are on two different vehicles. One total: their number. Half
// routed and unassigned requests are pairedRequestCost and unassignedRequestsCost.
struct SameVehicleCost final : RequestCouplingConstraint {
    static constexpr double kDefaultWeight = static_cast<double>(ScoreCalculator::kCouplingPenalty);
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit SameVehicleCost(double weight = kDefaultWeight)
        : RequestCouplingConstraint("sameVehicleCost", weight, kDefaultLevel) {}
    std::int64_t requestCost(const PdpRoutePlan& /*plan*/, const Delivery& /*delivery*/,
                             int pickupUnit, int /*pickupPosition*/, int dropoffUnit,
                             int /*dropoffPosition*/) const override {
        if (pickupUnit < 0 || dropoffUnit < 0) return 0;
        return pickupUnit != dropoffUnit ? 1 : 0;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_SAME_VEHICLE_COST_HPP
