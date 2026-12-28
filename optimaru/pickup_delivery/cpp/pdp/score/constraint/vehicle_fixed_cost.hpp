#ifndef PDP_SCORE_CONSTRAINT_VEHICLE_FIXED_COST_HPP
#define PDP_SCORE_CONSTRAINT_VEHICLE_FIXED_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// The price of using a vehicle. Per vehicle with at least one stop: Vehicle::fixedCost.
struct VehicleFixedCost final : detail::RouteWalksConstraint<VehicleFixedCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit VehicleFixedCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<VehicleFixedCost>("vehicleFixedCost", weight,
                                                         kDefaultLevel) {}
    static double of(const Vehicle& vehicle, const detail::RouteWalks::Totals& route) {
        return route.stops > 0 ? vehicle.fixedCost : 0.0;
    }

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.fixedCost == 0.0; }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_VEHICLE_FIXED_COST_HPP
