#ifndef PDP_SCORE_CONSTRAINT_MIN_CAPACITY_UTILIZATION_COST_HPP
#define PDP_SCORE_CONSTRAINT_MIN_CAPACITY_UTILIZATION_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Load missing to the target minimum. Per used vehicle with minLoadRatio > 0: max(0, capacity *
// minLoadRatio - summed demand of its pickups), in demand units.
struct MinCapacityUtilizationCost final : detail::RouteWalksConstraint<MinCapacityUtilizationCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MinCapacityUtilizationCost(double weight = kDefaultWeight)
        : detail::RouteWalksConstraint<MinCapacityUtilizationCost>("minCapacityUtilizationCost",
                                                                   weight, kDefaultLevel) {}
    static double of(const Vehicle& vehicle, const detail::RouteWalks::Totals& route) {
        return route.stops == 0 || vehicle.minLoadRatio <= 0
                       ? 0.0
                       : std::max(0.0, vehicle.capacity * vehicle.minLoadRatio - route.carried);
    }

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.minLoadRatio <= 0; }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_MIN_CAPACITY_UTILIZATION_COST_HPP
