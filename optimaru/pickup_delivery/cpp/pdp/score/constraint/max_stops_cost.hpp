#ifndef PDP_SCORE_CONSTRAINT_MAX_STOPS_COST_HPP
#define PDP_SCORE_CONSTRAINT_MAX_STOPS_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Stops over the limit; a request counts as two. Per vehicle with maxStops > 0: max(0, stops -
// maxStops).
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
