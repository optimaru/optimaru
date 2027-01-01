#ifndef PDP_SCORE_CONSTRAINT_MAX_ROUTE_RADIUS_COST_HPP
#define PDP_SCORE_CONSTRAINT_MAX_ROUTE_RADIUS_COST_HPP

#include "optimaru/score/constraint/geo.hpp"
#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Reach from the start depot over the limit. Per vehicle with maxRouteRadiusMeters > 0: max(0,
// haversine meters to its farthest stop - maxRouteRadiusMeters).
struct MaxRouteRadiusCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxRouteRadiusCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("maxRouteRadiusCost", weight, kDefaultLevel) {}
    double cost(const PdpRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || p.vehicles[u].maxRouteRadiusMeters <= 0) return 0;
        const Location& home = p.locations[p.vehicles[u].startLocationIndex];
        double furthest = 0;
        for (int i : m)
            furthest = std::max(furthest, optimaru::haversine_meters(
                                                  home, p.locations[p.nodes[i].locationIndex]));
        return std::max(0.0, furthest - p.vehicles[u].maxRouteRadiusMeters);
    }

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override {
        return vehicle.maxRouteRadiusMeters <= 0;
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_MAX_ROUTE_RADIUS_COST_HPP
