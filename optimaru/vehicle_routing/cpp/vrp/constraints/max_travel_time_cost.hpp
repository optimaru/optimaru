#ifndef VRP_CONSTRAINTS_MAX_TRAVEL_TIME_COST_HPP
#define VRP_CONSTRAINTS_MAX_TRAVEL_TIME_COST_HPP

#include "vrp/constraints/common.hpp"

namespace vrp {

// Hard, weight 1: maxTravelTimeCost -- driving seconds above the vehicle's
// Vehicle::maxTravelTime (the leg to the end depot counts when there is one). Raw
// cost per vehicle = max(0, driving seconds - maxTravelTime) while
// maxTravelTime > 0; 0 = within the limit, or no limit set (the pool list
// costs 0).
struct MaxTravelTimeCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxTravelTimeCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("maxTravelTimeCost", weight, kDefaultLevel) {}

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override {
        return vehicle.maxTravelTime <= 0;
    }

public:
    // A vehicle without the limit costs 0 whatever its route: a preview
    // there needs no route written out. With the limit, cost() reads the
    // written-out route.
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const VehicleRoutePlan& p, int u, const optimaru::ListPiece* /*pieces*/,
                        int /*count*/, double& out) const override {
        if (!detail::isPool(p, u) && !(p.vehicles[u].maxTravelTime <= 0)) return false;
        out = 0.0;
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || p.vehicles[u].maxTravelTime <= 0) return 0;
        return static_cast<double>(std::max<Seconds>(
                0, detail::routeMetrics(p, u, m).driving - p.vehicles[u].maxTravelTime));
    }
};

}  // namespace vrp

#endif  // VRP_CONSTRAINTS_MAX_TRAVEL_TIME_COST_HPP
