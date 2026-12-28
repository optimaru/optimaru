#ifndef VRP_SCORE_CONSTRAINT_ENCLOSING_CIRCLE_RADIUS_COST_HPP
#define VRP_SCORE_CONSTRAINT_ENCLOSING_CIRCLE_RADIUS_COST_HPP

#include <algorithm>
#include <vector>

#include "vrp/score/constraint/common.hpp"
#include "vrp/score/constraint/route_geometry.hpp"

namespace vrp {

// How spread out a route is. Per vehicle: the radius in meters of the smallest circle around its
// visits, without the depots; 0 below two visits.
struct EnclosingCircleRadiusCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit EnclosingCircleRadiusCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("enclosingCircleRadiusCost", weight, kDefaultLevel) {}
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& members) const override {
        if (detail::isPool(p, u) || members.size() < 2) return 0.0;
        // In the order of the plan's locations, so that the radius does not depend on the route's
        // order, not even in the last digit.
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
