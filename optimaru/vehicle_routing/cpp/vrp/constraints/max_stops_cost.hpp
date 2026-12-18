#ifndef VRP_CONSTRAINTS_MAX_STOPS_COST_HPP
#define VRP_CONSTRAINTS_MAX_STOPS_COST_HPP

#include "vrp/constraints/common.hpp"

namespace vrp {

// Hard, weight 1: maxStopsCost -- visits on a route beyond Vehicle::maxStops.
// Raw cost per vehicle = max(0, visits on the route - maxStops) while
// maxStops > 0, reload stops (Visit::reload) not counted; 0 = within the
// limit, or no limit set (the pool list costs 0).
struct MaxStopsCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxStopsCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("maxStopsCost", weight, kDefaultLevel) {}

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.maxStops <= 0; }

public:
    // A vehicle without the limit costs 0 whatever its route: a preview
    // there needs no route written out. With the limit, cost() reads the
    // written-out route.
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const VehicleRoutePlan& p, int u, const optimaru::ListPiece* /*pieces*/,
                        int /*count*/, double& out) const override {
        if (!detail::isPool(p, u) && !(p.vehicles[u].maxStops <= 0)) return false;
        out = 0.0;
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || p.vehicles[u].maxStops <= 0) return 0;
        int stops = 0;
        for (int i : m) stops += p.visits[static_cast<std::size_t>(i)].reload ? 0 : 1;
        return static_cast<double>(std::max(0, stops - p.vehicles[u].maxStops));
    }
};

}  // namespace vrp

#endif  // VRP_CONSTRAINTS_MAX_STOPS_COST_HPP
