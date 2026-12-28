#ifndef PDP_SCORE_CONSTRAINT_UNASSIGNED_REQUESTS_COST_HPP
#define PDP_SCORE_CONSTRAINT_UNASSIGNED_REQUESTS_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Service minutes of the requests with both stops unassigned, at least 1 each
// (PdpRoutePlan::unassignedPenalty), one total. A half routed request is pairedRequestCost. The
// weight is in units of the level in effect; the calculator folds medium into soft (kMediumFold in
// domain.hpp).
struct UnassignedRequestsCost final : RequestCouplingConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit UnassignedRequestsCost(double weight = kDefaultWeight)
        : RequestCouplingConstraint("unassignedRequestsCost", weight, kDefaultLevel) {}
    std::int64_t requestCost(const PdpRoutePlan& plan, const Delivery& delivery, int pickupUnit,
                             int /*pickupPosition*/, int dropoffUnit,
                             int /*dropoffPosition*/) const override {
        if (pickupUnit >= 0 || dropoffUnit >= 0) return 0;
        return plan.unassignedPenalty(delivery);
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_UNASSIGNED_REQUESTS_COST_HPP
