#ifndef PDP_SCORE_CONSTRAINT_VEHICLE_MAX_END_TIME_COST_HPP
#define PDP_SCORE_CONSTRAINT_VEHICLE_MAX_END_TIME_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Routes that end after the vehicle's own deadline (a stop's window is maxEndTimeCost). Per vehicle
// with maxEndTime > 0: max(0, route end - maxEndTime) seconds.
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
