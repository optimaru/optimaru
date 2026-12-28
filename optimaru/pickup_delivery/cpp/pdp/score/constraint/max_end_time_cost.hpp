#ifndef PDP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP
#define PDP_SCORE_CONSTRAINT_MAX_END_TIME_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Lateness of the stops. Per vehicle: the sum over its stops of ceil(max(0, arrival + service -
// maxEndTime) / 60 s), measured from the arrival, not the service start. The vehicle's own end time
// is vehicleMaxEndTimeCost.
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
