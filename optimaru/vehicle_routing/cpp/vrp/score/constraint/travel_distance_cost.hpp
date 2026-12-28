#ifndef VRP_SCORE_CONSTRAINT_TRAVEL_DISTANCE_COST_HPP
#define VRP_SCORE_CONSTRAINT_TRAVEL_DISTANCE_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Driving distance. Per vehicle: the meters of its route, the leg to the end depot included, on its
// profile's distance matrix, times its Vehicle::unitDistanceCost. No piecewise preview: a move is
// previewed by walking the written-out route.
struct TravelDistanceCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TravelDistanceCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("travelDistanceCost", weight, kDefaultLevel) {}
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        return static_cast<double>(detail::routeMeters(p, u, m)) * p.vehicles[u].unitDistanceCost;
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_TRAVEL_DISTANCE_COST_HPP
