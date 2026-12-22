#ifndef PDP_SCORE_CONSTRAINT_VEHICLE_MAX_END_TIME_COST_HPP
#define PDP_SCORE_CONSTRAINT_VEHICLE_MAX_END_TIME_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Hard, weight 1: vehicleMaxEndTimeCost — the route end (the last stop's
// departure, or the arrival at the end depot when there is one) after the vehicle's
// Vehicle::maxEndTime. Raw cost per vehicle = max(0, endTime - maxEndTime)
// seconds while maxEndTime > 0; 0 = back in time, or no limit set (the pool
// list costs 0). A stop's own time window is maxEndTimeCost.
struct VehicleMaxEndTimeCost final : detail::RouteWalksConstraint<VehicleMaxEndTimeCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VehicleMaxEndTimeCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<VehicleMaxEndTimeCost>("vehicleMaxEndTimeCost", weight,
                                                              kDefaultLevel) {}
    static std::int64_t of(const Vehicle& vehicle, const detail::RouteWalks::Totals& route) {
        return vehicle.maxEndTime > 0 ? std::max<Seconds>(0, route.endTime - vehicle.maxEndTime)
                                      : 0;
    }

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.maxEndTime <= 0; }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_VEHICLE_MAX_END_TIME_COST_HPP
