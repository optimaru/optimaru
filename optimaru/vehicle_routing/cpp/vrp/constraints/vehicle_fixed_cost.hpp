#ifndef VRP_CONSTRAINTS_VEHICLE_FIXED_COST_HPP
#define VRP_CONSTRAINTS_VEHICLE_FIXED_COST_HPP

#include "vrp/constraints/common.hpp"

namespace vrp {

// Soft, weight 1: vehicleFixedCost -- the price of putting a vehicle on the
// road. Raw cost per vehicle = Vehicle::fixedCost when it serves at least one
// visit; 0 = an unused vehicle (and the pool list).
struct VehicleFixedCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit VehicleFixedCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("vehicleFixedCost", weight, kDefaultLevel) {}

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.fixedCost == 0; }

public:
    // A route's cost is its vehicle's fixed cost when it holds a visit,
    // which the pieces of a preview tell without writing it out.
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const VehicleRoutePlan& p, int u, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        bool any = false;
        for (int i = 0; i < count; ++i) any = any || pieces[i].size() > 0;
        out = detail::isPool(p, u) || !any ? 0.0 : p.vehicles[u].fixedCost;
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        return detail::isPool(p, u) || m.empty() ? 0.0 : p.vehicles[u].fixedCost;
    }
};

}  // namespace vrp

#endif  // VRP_CONSTRAINTS_VEHICLE_FIXED_COST_HPP
