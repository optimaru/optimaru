#ifndef VRP_SCORE_CONSTRAINT_MIN_CAPACITY_UTILIZATION_COST_HPP
#define VRP_SCORE_CONSTRAINT_MIN_CAPACITY_UTILIZATION_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Load missing to the target minimum. Per used vehicle with minLoadRatio > 0: max(0, capacity *
// minLoadRatio - summed demand), in demand units.
struct MinCapacityUtilizationCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MinCapacityUtilizationCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("minCapacityUtilizationCost", weight, kDefaultLevel) {}

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.minLoadRatio <= 0; }

public:
    // Costs nothing without the ratio; with it, cost() reads the written-out route.
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const VehicleRoutePlan& p, int u, const optimaru::ListPiece* /*pieces*/,
                        int /*count*/, double& out) const override {
        if (!detail::isPool(p, u) && !(p.vehicles[u].minLoadRatio <= 0)) return false;
        out = 0.0;
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u) || m.empty() || p.vehicles[u].minLoadRatio <= 0) return 0;
        std::int64_t load = 0;
        for (int i : m) load += p.visits[i].demand;
        return std::max(0.0, p.vehicles[u].capacity * p.vehicles[u].minLoadRatio - load);
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_MIN_CAPACITY_UTILIZATION_COST_HPP
