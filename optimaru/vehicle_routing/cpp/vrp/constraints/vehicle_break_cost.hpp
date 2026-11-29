#ifndef VRP_CONSTRAINTS_VEHICLE_BREAK_COST_HPP
#define VRP_CONSTRAINTS_VEHICLE_BREAK_COST_HPP

#include "vrp/constraints/common.hpp"

namespace vrp {

// Hard, weight 1: vehicleBreakCost -- the minutes, rounded up, by which a
// driver's break (Vehicle::breaks) starts after its latestStart. Where a route
// takes each break is walkSchedule's rule (vrp/model/schedule.hpp): in its
// window whenever the route allows, late only when the route reaches the leg
// too late. Raw cost per vehicle = the sum over its breaks taken of
// ceil(max(0, start - latestStart) / 60 s); 0 = every break starts in its
// window, or no break given (the pool list and an idle vehicle cost 0).
struct VehicleBreakCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VehicleBreakCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("vehicleBreakCost", weight, kDefaultLevel) {}
    // A vehicle without a break costs 0 whatever its route: answered without
    // writing the candidate route out. Otherwise declined, for cost().
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const VehicleRoutePlan& p, int u, const optimaru::ListPiece*, int,
                        double& out) const override {
        if (!detail::isPool(p, u) && !p.vehicles[u].breaks.empty()) return false;
        out = 0.0;
        return true;
    }

    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        return static_cast<double>(lateBreakMinutes(p, u, m));
    }
};

}  // namespace vrp

#endif  // VRP_CONSTRAINTS_VEHICLE_BREAK_COST_HPP
