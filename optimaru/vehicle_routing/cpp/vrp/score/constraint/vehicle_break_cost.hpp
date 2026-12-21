#ifndef VRP_SCORE_CONSTRAINT_VEHICLE_BREAK_COST_HPP
#define VRP_SCORE_CONSTRAINT_VEHICLE_BREAK_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Hard, weight 1: vehicleBreakCost -- the minutes, rounded up, by which a
// driver's break (Vehicle::breaks) starts after its latestStart. Where a route
// takes each break is walkSchedule's rule (vrp/model/schedule.hpp): in its
// window whenever the route allows, late only when the route reaches the leg
// too late. Raw cost per vehicle = the sum over its breaks taken of
// ceil(max(0, start - latestStart) / 60 s); 0 = every break starts in its
// window, or no break given (the pool list and an idle vehicle cost 0).
struct VehicleBreakCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VehicleBreakCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("vehicleBreakCost", weight, kDefaultLevel) {}
    // It evaluates the vehicles that list breaks: on any other vehicle it costs 0 whatever the
    // route, so the calculator never asks it there (on a plan without them, never at all), and the
    // literal offset (clip = false) charges only those vehicles.
    void on_reset(const VehicleRoutePlan& plan) override {
        scope_.clear();
        for (std::size_t v = 0; v < plan.vehicles.size(); ++v) {
            if (!plan.vehicles[v].breaks.empty()) scope_.push_back(static_cast<int>(v));
        }
    }
    const std::vector<int>* scoped_units() const override { return &scope_; }

    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (detail::isPool(p, u)) return 0;
        return static_cast<double>(lateBreakMinutes(p, u, m));
    }

private:
    std::vector<int> scope_;
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_VEHICLE_BREAK_COST_HPP
