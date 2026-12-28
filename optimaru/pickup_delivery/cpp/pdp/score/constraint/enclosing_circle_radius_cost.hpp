#ifndef PDP_SCORE_CONSTRAINT_ENCLOSING_CIRCLE_RADIUS_COST_HPP
#define PDP_SCORE_CONSTRAINT_ENCLOSING_CIRCLE_RADIUS_COST_HPP

#include <algorithm>
#include <vector>

#include "pdp/score/constraint/common.hpp"
#include "pdp/score/constraint/route_geometry.hpp"

namespace pdp {

// How spread out a route is. Per vehicle: the radius in meters of the smallest circle around its
// stops, without the depots; 0 below two stops.
struct EnclosingCircleRadiusCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit EnclosingCircleRadiusCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("enclosingCircleRadiusCost", weight, kDefaultLevel) {}
    double cost(const PdpRoutePlan& p, int u, const std::vector<int>& members) const override {
        if (detail::isPool(p, u) || members.size() < 2) return 0.0;
        // In the order of the plan's locations, so that the radius does not depend on the route's
        // order, not even in the last digit.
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
