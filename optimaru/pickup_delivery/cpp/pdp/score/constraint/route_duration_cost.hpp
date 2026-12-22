#ifndef PDP_SCORE_CONSTRAINT_ROUTE_DURATION_COST_HPP
#define PDP_SCORE_CONSTRAINT_ROUTE_DURATION_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Soft, weight 0 (opt-in, default_enabled = false): routeDurationCost — the
// working time of each used vehicle. Raw cost per vehicle = endTime -
// departureTime in seconds (waiting and service included; the leg to the end
// depot when there is one); 0 for an unused vehicle (and for the pool list).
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
