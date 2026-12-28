#ifndef VRP_SCORE_CONSTRAINT_VEHICLE_BREAK_COST_HPP
#define VRP_SCORE_CONSTRAINT_VEHICLE_BREAK_COST_HPP

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Breaks that start late. Per vehicle: the sum over its breaks taken of ceil(max(0, start -
// latestStart) / 60 s). walkSchedule (vrp/model/schedule.hpp) decides where a route takes each
// break.
struct VehicleBreakCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VehicleBreakCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("vehicleBreakCost", weight, kDefaultLevel) {}
    // Evaluates only the vehicles that list breaks.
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
