#ifndef VRP_SCORE_CONSTRAINT_VEHICLE_CAPACITIES_COST_HPP
#define VRP_SCORE_CONSTRAINT_VEHICLE_CAPACITIES_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Hard, weight 1: vehicleCapacitiesCost -- the demand a vehicle carries beyond
// what it can hold in its extra capacity dimensions (weight, volume, ...):
// Vehicle::capacities against Visit::demands, beside the one dimension of
// vehicleCapacityCost. Raw cost per vehicle = the sum over the dimensions d of
// max(0, summed demands[d] of its visits - capacities[d]); 0 = within every
// capacity, or no dimension given (the pool list costs 0). The dimensions are
// added as they are, so give them in units of comparable size or reweigh the
// constraint. On a plan where some load is picked up on the route
// (VehicleRoutePlan::hasPickups) or with reload stops (hasReloads) each summed
// demand becomes the most the route carries at any one point in that
// dimension (detail::PeakLoad): per trip, on a route with reload stops.
struct VehicleCapacitiesCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VehicleCapacitiesCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("vehicleCapacitiesCost", weight, kDefaultLevel) {}
    // It evaluates the vehicles that list capacities (all of them or none, since every vehicle
    // lists as many): on any other vehicle it costs 0 whatever the route, so the calculator never
    // asks it there (on a plan without them, never at all), and the literal offset (clip = false)
    // charges only those vehicles.
    void on_reset(const VehicleRoutePlan& plan) override {
        scope_.clear();
        for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
            if (!plan.vehicles[v].capacities.empty()) scope_.push_back(static_cast<int>(v));
        }
        profile_ = plan.hasLoadProfiles();
        if (profile_) peakLoad_.reset(plan);
    }
    const std::vector<int>* scoped_units() const override { return &scope_; }

    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        const std::vector<int>& capacities = p.vehicles[u].capacities;
        std::int64_t over = 0;
        for (std::size_t d = 0; d < capacities.size(); ++d) {
            const auto demandOf = [d](const Visit& visit) -> std::int64_t {
                return d < visit.demands.size() ? visit.demands[d] : 0;
            };
            std::int64_t load = 0;
            if (profile_) {
                load = peakLoad_(p, m, demandOf);
            } else {
                for (int i : m) load += demandOf(p.visits[i]);
            }
            over += std::max<std::int64_t>(0, load - capacities[d]);
        }
        return static_cast<double>(over);
    }

private:
    std::vector<int> scope_;
    bool profile_ = false;
    detail::PeakLoad peakLoad_;
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_VEHICLE_CAPACITIES_COST_HPP
