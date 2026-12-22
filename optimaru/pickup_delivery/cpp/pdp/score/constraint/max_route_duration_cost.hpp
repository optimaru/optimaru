#ifndef PDP_SCORE_CONSTRAINT_MAX_ROUTE_DURATION_COST_HPP
#define PDP_SCORE_CONSTRAINT_MAX_ROUTE_DURATION_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Hard, weight 1: maxRouteDurationCost — route duration (departure to route
// end, waiting and service included; the leg to the end depot when there is one)
// above Vehicle::maxRouteDuration. Raw cost per vehicle = max(0, endTime -
// departureTime - maxRouteDuration) seconds while maxRouteDuration > 0;
// 0 = within the limit, or no limit set (the pool list costs 0).
struct MaxRouteDurationCost final : detail::RouteWalksConstraint<MaxRouteDurationCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxRouteDurationCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<MaxRouteDurationCost>("maxRouteDurationCost", weight,
                                                             kDefaultLevel) {}
    static std::int64_t of(const Vehicle& vehicle, const detail::RouteWalks::Totals& route) {
        return vehicle.maxRouteDuration > 0
                       ? std::max<Seconds>(0, route.endTime - vehicle.departureTime -
                                                      vehicle.maxRouteDuration)
                       : 0;
    }

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override {
        return vehicle.maxRouteDuration <= 0;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_MAX_ROUTE_DURATION_COST_HPP
