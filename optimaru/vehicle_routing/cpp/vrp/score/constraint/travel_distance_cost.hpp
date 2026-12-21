#ifndef VRP_SCORE_CONSTRAINT_TRAVEL_DISTANCE_COST_HPP
#define VRP_SCORE_CONSTRAINT_TRAVEL_DISTANCE_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Soft, weight 0 (opt-in): travelDistanceCost -- each vehicle's driving
// meters for the whole route, start depot -> visits..., plus the leg to the
// end depot when the route has one, read from the distance matrix of the
// vehicle's profile. Raw cost per vehicle = its driving meters times its
// Vehicle::unitDistanceCost (1 by default, so the meters themselves); 0 = a
// vehicle that stays parked (and the pool list). Give it a weight to price distance
// beside or instead of travelTimeCost. It has no piecewise preview: a move
// is previewed by writing the candidate route out and walking it.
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
