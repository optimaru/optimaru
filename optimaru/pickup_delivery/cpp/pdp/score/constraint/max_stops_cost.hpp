#ifndef PDP_SCORE_CONSTRAINT_MAX_STOPS_COST_HPP
#define PDP_SCORE_CONSTRAINT_MAX_STOPS_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Hard, weight 1: maxStopsCost — pickup and dropoff stops above
// Vehicle::maxStops (a request counts as two). Raw cost per vehicle =
// max(0, stop count - maxStops) while maxStops > 0; 0 = within the cap, or no
// cap set (the pool list costs 0).
struct MaxStopsCost final : detail::RouteWalksConstraint<MaxStopsCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxStopsCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<MaxStopsCost>("maxStopsCost", weight, kDefaultLevel) {}
    static std::int64_t of(const Vehicle& vehicle, const detail::RouteWalks::Totals& route) {
        return vehicle.maxStops > 0 ? std::max(0, route.stops - vehicle.maxStops) : 0;
    }

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.maxStops <= 0; }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_MAX_STOPS_COST_HPP
