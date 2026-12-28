#ifndef PDP_SCORE_CONSTRAINT_TRAVEL_DISTANCE_COST_HPP
#define PDP_SCORE_CONSTRAINT_TRAVEL_DISTANCE_COST_HPP

#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Driving distance. Per vehicle: the meters of its route, the leg to the end depot included, on its
// profile's distance matrix. A move is previewed by walking the written-out route.
struct TravelDistanceCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TravelDistanceCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("travelDistanceCost", weight, kDefaultLevel) {}
    double cost(const PdpRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        return static_cast<double>(detail::routeMeters(p, u, m));
    }
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_TRAVEL_DISTANCE_COST_HPP
