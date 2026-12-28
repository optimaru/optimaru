#ifndef PDP_SCORE_CONSTRAINT_PAIRED_REQUEST_COST_HPP
#define PDP_SCORE_CONSTRAINT_PAIRED_REQUEST_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Requests with one stop routed and the other not. One total: their number.
struct PairedRequestCost final : RequestCouplingConstraint {
    static constexpr double kDefaultWeight = static_cast<double>(ScoreCalculator::kCouplingPenalty);
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit PairedRequestCost(double weight = kDefaultWeight)
        : RequestCouplingConstraint("pairedRequestCost", weight, kDefaultLevel) {}
    std::int64_t requestCost(const PdpRoutePlan& /*plan*/, const Delivery& /*delivery*/,
                             int pickupUnit, int /*pickupPosition*/, int dropoffUnit,
                             int /*dropoffPosition*/) const override {
        return (pickupUnit >= 0) != (dropoffUnit >= 0) ? 1 : 0;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_PAIRED_REQUEST_COST_HPP
