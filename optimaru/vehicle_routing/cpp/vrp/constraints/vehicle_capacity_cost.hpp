#ifndef VRP_CONSTRAINTS_VEHICLE_CAPACITY_COST_HPP
#define VRP_CONSTRAINTS_VEHICLE_CAPACITY_COST_HPP

#include "vrp/constraints/route_sums.hpp"

namespace vrp {

// Hard, weight 1: vehicleCapacityCost -- the demand a vehicle carries beyond
// what it can hold. Raw cost per vehicle = max(0, summed demand of its visits
// - capacity); 0 = within capacity (the pool list costs 0). Previewed in
// O(pieces) from the shared load sums. On a plan where some load is picked up
// on the route (VehicleRoutePlan::hasPickups) or with reload stops
// (hasReloads) the summed demand becomes the most the route carries at any one
// point (detail::PeakLoad), per trip on a route with reload stops, and a
// preview writes the candidate route out.
struct VehicleCapacityCost final : detail::SummedUnitConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VehicleCapacityCost(double weight = kDefaultWeight)
        : SummedUnitConstraint("vehicleCapacityCost", weight, kDefaultLevel) {}

    void on_reset(const VehicleRoutePlan& plan) override {
        SummedUnitConstraint::on_reset(plan);
        profile_ = plan.hasLoadProfiles();
        if (profile_) peakLoad_.reset(plan);
    }
    // Sampled after on_reset: a peak is no sum of the pieces.
    bool supports_piecewise_preview() const override { return !profile_; }

    bool piecewise_cost(const VehicleRoutePlan& plan, int unit, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        if (profile_) return false;
        if (detail::isPool(plan, unit)) {
            out = 0.0;
            return true;
        }
        std::int64_t demand = 0;
        for (int i = 0; i < count; ++i) demand += sums_->loadOf(pieces[i]);
        const std::int64_t over = demand - plan.vehicles[unit].capacity;
        out = over > 0 ? static_cast<double>(over) : 0.0;
        return true;
    }

    double cost(const VehicleRoutePlan& plan, int unit,
                const std::vector<int>& members) const override {
        if (detail::isPool(plan, unit)) return 0.0;  // the unassigned pool
        std::int64_t demand = 0;
        if (profile_) {
            demand = peakLoad_(plan, members, [](const Visit& visit) { return visit.demand; });
        } else {
            for (int visitIndex : members) demand += plan.visits[visitIndex].demand;
        }
        const std::int64_t over = demand - plan.vehicles[unit].capacity;
        return over > 0 ? static_cast<double>(over) : 0.0;
    }

private:
    bool profile_ = false;
    detail::PeakLoad peakLoad_;
};

}  // namespace vrp

#endif  // VRP_CONSTRAINTS_VEHICLE_CAPACITY_COST_HPP
