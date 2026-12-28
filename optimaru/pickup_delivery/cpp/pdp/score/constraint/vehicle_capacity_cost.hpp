#ifndef PDP_SCORE_CONSTRAINT_VEHICLE_CAPACITY_COST_HPP
#define PDP_SCORE_CONSTRAINT_VEHICLE_CAPACITY_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Overload. Per vehicle: the sum over its stops of max(0, load after the stop - capacity), in
// demand units. The load rises at a pickup and falls at its dropoff.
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
