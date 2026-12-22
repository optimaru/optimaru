#ifndef PDP_SCORE_CONSTRAINT_MAX_TRAVEL_TIME_COST_HPP
#define PDP_SCORE_CONSTRAINT_MAX_TRAVEL_TIME_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Hard, weight 1: maxTravelTimeCost — driving seconds above the vehicle's
// Vehicle::maxTravelTime (the leg to the end depot counts when there is one). Raw
// cost per vehicle = max(0, driving seconds - maxTravelTime) while
// maxTravelTime > 0; 0 = within the limit, or no limit set (the pool list
// costs 0).
struct MaxTravelTimeCost final : detail::RouteWalksConstraint<MaxTravelTimeCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxTravelTimeCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<MaxTravelTimeCost>("maxTravelTimeCost", weight,
                                                          kDefaultLevel) {}
    static std::int64_t of(const Vehicle& vehicle, const detail::RouteWalks::Totals& route) {
        return vehicle.maxTravelTime > 0
                       ? std::max<Seconds>(0, route.driving - vehicle.maxTravelTime)
                       : 0;
    }

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override {
        return vehicle.maxTravelTime <= 0;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_MAX_TRAVEL_TIME_COST_HPP
