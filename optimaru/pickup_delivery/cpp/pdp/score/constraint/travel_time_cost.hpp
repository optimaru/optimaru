#ifndef PDP_SCORE_CONSTRAINT_TRAVEL_TIME_COST_HPP
#define PDP_SCORE_CONSTRAINT_TRAVEL_TIME_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Soft, weight 1: travelTimeCost — each vehicle's driving seconds for the
// whole route, start depot -> nodes..., plus the leg to the end depot when
// the route has one. Raw cost per vehicle = those driving seconds; a
// vehicle that stays parked drives nothing and costs 0 (so does the pool).
struct TravelTimeCost final : detail::RouteWalksConstraint<TravelTimeCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TravelTimeCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<TravelTimeCost>("travelTimeCost", weight, kDefaultLevel) {}
    static std::int64_t of(const Vehicle& /*vehicle*/, const detail::RouteWalks::Totals& route) {
        return route.driving;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_TRAVEL_TIME_COST_HPP
