#ifndef VRP_CONSTRAINTS_VEHICLE_CAPACITIES_COST_HPP
#define VRP_CONSTRAINTS_VEHICLE_CAPACITIES_COST_HPP

#include "vrp/constraints/common.hpp"

namespace vrp {

// Hard, weight 1: vehicleCapacitiesCost -- the demand a vehicle carries beyond
// what it can hold in its extra capacity dimensions (weight, volume, ...):
// Vehicle::capacities against Visit::demands, beside the one dimension of
// vehicleCapacityCost. Raw cost per vehicle = the sum over the dimensions d of
// max(0, summed demands[d] of its visits - capacities[d]); 0 = within every
// capacity, or no dimension given (the pool list costs 0). The dimensions are
// added as they are, so give them in units of comparable size or reweigh the
// constraint.
struct VehicleCapacitiesCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VehicleCapacitiesCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("vehicleCapacitiesCost", weight, kDefaultLevel) {}
    // A vehicle without a dimension costs 0 whatever its route: answered without
    // writing the candidate route out. Otherwise declined, for cost().
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const VehicleRoutePlan& p, int u, const optimaru::ListPiece*, int,
                        double& out) const override {
        if (!detail::isPool(p, u) && !p.vehicles[u].capacities.empty()) return false;
        out = 0.0;
        return true;
    }

    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        const std::vector<int>& capacities = p.vehicles[u].capacities;
        std::int64_t over = 0;
        for (std::size_t d = 0; d < capacities.size(); ++d) {
            std::int64_t load = 0;
            for (int i : m) {
                const std::vector<int>& demands = p.visits[i].demands;
                if (d < demands.size()) load += demands[d];
            }
            over += std::max<std::int64_t>(0, load - capacities[d]);
        }
        return static_cast<double>(over);
    }
};

}  // namespace vrp

#endif  // VRP_CONSTRAINTS_VEHICLE_CAPACITIES_COST_HPP
