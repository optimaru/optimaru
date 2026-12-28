#ifndef VRP_SCORE_CONSTRAINT_MAX_ROUTE_RADIUS_COST_HPP
#define VRP_SCORE_CONSTRAINT_MAX_ROUTE_RADIUS_COST_HPP

#include "vrp/score/constraint/common.hpp"
#include "vrp/score/constraint/route_geometry.hpp"

namespace vrp {

// Reach from the start depot over the limit. Per vehicle with maxRouteRadiusMeters > 0: max(0,
// haversine meters to its farthest visit - maxRouteRadiusMeters).
struct MaxRouteRadiusCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxRouteRadiusCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("maxRouteRadiusCost", weight, kDefaultLevel) {}

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override {
        return vehicle.maxRouteRadiusMeters <= 0;
    }

public:
    // Costs nothing without the limit; with it, cost() reads the written-out route.
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const VehicleRoutePlan& p, int u, const optimaru::ListPiece* /*pieces*/,
                        int /*count*/, double& out) const override {
        if (!detail::isPool(p, u) && !(p.vehicles[u].maxRouteRadiusMeters <= 0)) return false;
        out = 0.0;
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || p.vehicles[u].maxRouteRadiusMeters <= 0) return 0;
        const Location& home = p.locations[p.vehicles[u].startLocationIndex];
        double furthest = 0;
        for (int i : m)
            furthest = std::max(furthest, detail::haversineMeters(
                                                  home, p.locations[p.visits[i].locationIndex]));
        return std::max(0.0, furthest - p.vehicles[u].maxRouteRadiusMeters);
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_MAX_ROUTE_RADIUS_COST_HPP
