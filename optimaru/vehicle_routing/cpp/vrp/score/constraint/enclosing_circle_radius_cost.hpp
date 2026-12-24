#ifndef VRP_SCORE_CONSTRAINT_ENCLOSING_CIRCLE_RADIUS_COST_HPP
#define VRP_SCORE_CONSTRAINT_ENCLOSING_CIRCLE_RADIUS_COST_HPP

#include <algorithm>
#include <vector>

#include "vrp/score/constraint/common.hpp"
#include "vrp/score/constraint/route_geometry.hpp"

namespace vrp {

// Soft, weight 0 (opt-in, default_enabled = false): enclosingCircleRadiusCost
// -- how spread out a route is. Raw cost per vehicle = the radius in meters of
// the smallest circle enclosing its visits (the depot is deliberately not a
// point, unlike maxRouteRadiusCost which measures from the depot); 0 for a
// route with fewer than two visits (and for the pool list). Opt-in so adding
// it does not change the default scoring: give it a weight to prefer
// compact routes.
struct EnclosingCircleRadiusCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit EnclosingCircleRadiusCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("enclosingCircleRadiusCost", weight, kDefaultLevel) {}
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& members) const override {
        if (detail::isPool(p, u) || members.size() < 2) return 0.0;
        // Read in the order of the plan's locations, not of the route: the radius of the same
        // stops is then the same number to the last digit whatever their order, so that
        // reordering a route never looks like a gain of rounding noise.
        std::vector<int> rows;
        rows.reserve(members.size());
        for (int i : members) rows.push_back(p.visits[i].locationIndex);
        std::sort(rows.begin(), rows.end());
        std::vector<Location> locations;
        locations.reserve(rows.size());
        for (int row : rows) locations.push_back(p.locations[row]);
        return detail::smallestEnclosingRadius(locations);
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_ENCLOSING_CIRCLE_RADIUS_COST_HPP
