#ifndef PDP_SCORE_CONSTRAINT_VEHICLE_FIXED_COST_HPP
#define PDP_SCORE_CONSTRAINT_VEHICLE_FIXED_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Soft, weight 1: vehicleFixedCost — the price of putting a vehicle on the
// road at all. Raw cost per vehicle = Vehicle::fixedCost while it serves at
// least one stop; 0 for an unused vehicle (and for the pool list).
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
