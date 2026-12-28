#ifndef VRP_SCORE_CONSTRAINT_LATENCY_COST_HPP
#define VRP_SCORE_CONSTRAINT_LATENCY_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// How long the visits wait for their vehicle. Per vehicle: the sum over its visits of max(0,
// arrival - vehicle departure), in seconds.
struct LatencyCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LatencyCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("latencyCost", weight, kDefaultLevel) {}
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        return static_cast<double>(detail::routeMetrics(p, u, m).latency);
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_LATENCY_COST_HPP
