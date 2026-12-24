#ifndef PDP_SCORE_CONSTRAINT_ENCLOSING_CIRCLE_RADIUS_COST_HPP
#define PDP_SCORE_CONSTRAINT_ENCLOSING_CIRCLE_RADIUS_COST_HPP

#include <algorithm>
#include <vector>

#include "pdp/score/constraint/common.hpp"
#include "pdp/score/constraint/route_geometry.hpp"

namespace pdp {

// Soft, weight 0 (opt-in, default_enabled = false): enclosingCircleRadiusCost
// — how spread out a route is. Raw cost per vehicle = the radius in meters of
// the smallest circle enclosing its stop points (home excluded); 0 for a
// route with fewer than two stops (and for the pool list). Give it a weight
// to prefer compact routes.
struct EnclosingCircleRadiusCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit EnclosingCircleRadiusCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("enclosingCircleRadiusCost", weight, kDefaultLevel) {}
    double cost(const PdpRoutePlan& p, int u, const std::vector<int>& members) const override {
        if (detail::isPool(p, u) || members.size() < 2) return 0.0;
        // Read in the order of the plan's locations, not of the route: the radius of the same
        // stops is then the same number to the last digit whatever their order, so that
        // reordering a route never looks like a gain of rounding noise.
        std::vector<int> rows;
        rows.reserve(members.size());
        for (int i : members) rows.push_back(p.nodes[i].locationIndex);
        std::sort(rows.begin(), rows.end());
        std::vector<Location> locations;
        locations.reserve(rows.size());
        for (int row : rows) locations.push_back(p.locations[row]);
        return detail::smallestEnclosingRadius(locations);
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_ENCLOSING_CIRCLE_RADIUS_COST_HPP
