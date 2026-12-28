#ifndef PDP_SCORE_CONSTRAINT_ROUTE_DURATION_COST_HPP
#define PDP_SCORE_CONSTRAINT_ROUTE_DURATION_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// How long each route takes. Per used vehicle: route end - departure time, in seconds. The end is
// the arrival at the end depot, or the departure from the last stop.
struct RouteDurationCost final : detail::RouteWalksConstraint<RouteDurationCost> {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit RouteDurationCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<RouteDurationCost>("routeDurationCost", weight,
                                                          kDefaultLevel) {}
    static std::int64_t of(const Vehicle& vehicle, const detail::RouteWalks::Totals& route) {
        return route.endTime - vehicle.departureTime;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_ROUTE_DURATION_COST_HPP
