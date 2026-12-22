#ifndef PDP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP
#define PDP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Hard, weight 1: maxEndTimeCost — the minutes a node's service runs past the
// end of its time window (Node::maxEndTime), rounded up. Raw cost per vehicle
// = the sum over its nodes of ceilToMinutes(arrival + serviceDuration -
// maxEndTime); 0 = every stop finishes inside its window (the pool list
// costs 0). The vehicle's own end-of-shift bound is vehicleMaxEndTimeCost.
struct MaxEndTimeCost final : detail::RouteWalksConstraint<MaxEndTimeCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxEndTimeCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<MaxEndTimeCost>("maxEndTimeCost", weight, kDefaultLevel) {}
    static std::int64_t of(const Vehicle& /*vehicle*/, const detail::RouteWalks::Totals& route) {
        return route.late;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP
