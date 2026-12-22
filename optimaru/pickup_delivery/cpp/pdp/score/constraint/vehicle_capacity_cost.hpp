#ifndef PDP_SCORE_CONSTRAINT_VEHICLE_CAPACITY_COST_HPP
#define PDP_SCORE_CONSTRAINT_VEHICLE_CAPACITY_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Hard, weight 1: vehicleCapacityCost — the running load along a route
// exceeding what the vehicle can carry. Load rises at a pickup and falls at
// the matching dropoff, so what has to fit is the PEAK in between, not the
// route total — and the overshoot is charged at every node it persists
// through, exactly like the full recompute. Raw cost per vehicle = the sum
// over its nodes of max(0, load after the node - capacity), in demand units;
// 0 = the load never exceeds the capacity (the pool list costs 0).
struct VehicleCapacityCost final : detail::RouteWalksConstraint<VehicleCapacityCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VehicleCapacityCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<VehicleCapacityCost>("vehicleCapacityCost", weight,
                                                            kDefaultLevel) {}
    static std::int64_t of(const Vehicle& /*vehicle*/, const detail::RouteWalks::Totals& route) {
        return route.excess;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_VEHICLE_CAPACITY_COST_HPP
