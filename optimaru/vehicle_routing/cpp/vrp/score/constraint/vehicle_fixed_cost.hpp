#ifndef VRP_SCORE_CONSTRAINT_VEHICLE_FIXED_COST_HPP
#define VRP_SCORE_CONSTRAINT_VEHICLE_FIXED_COST_HPP

#include <cmath>

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// The price of using a vehicle. Per vehicle with at least one visit: Vehicle::fixedCost.
struct VehicleFixedCost final : detail::MeasuredUnitConstraint<VehicleFixedCost> {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit VehicleFixedCost(double weight = kDefaultWeight)
        : MeasuredUnitConstraint("vehicleFixedCost", weight, kDefaultLevel) {}

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override { return vehicle.fixedCost == 0; }

public:
    // A measure is a whole number: with a fractional fixed cost (or one from 2^53 on)
    // piecewise_cost() prices the routes.
    bool measurable(const VehicleRoutePlan& plan) const {
        for (const Vehicle& vehicle : plan.vehicles) {
            if (!wholeCost(vehicle.fixedCost)) return false;
        }
        return true;
    }
    static bool wholeCost(double fixed) {
        return std::trunc(fixed) == fixed && std::fabs(fixed) < 0x1p53;
    }

    bool measure(const detail::RouteSumsContext::Route& route, std::int64_t& out) const {
        const double fixed = route.vehicle().fixedCost;
        if (route.empty() || fixed == 0.0) {
            out = 0;
            return true;
        }
        if (!wholeCost(fixed)) return false;
        out = static_cast<std::int64_t>(fixed);
        return true;
    }
    bool piecewise_cost(const VehicleRoutePlan& p, int u, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        if (MeasuredUnitConstraint::piecewise_cost(p, u, pieces, count, out)) return true;
        bool any = false;
        for (int i = 0; i < count; ++i) any = any || pieces[i].size() > 0;
        out = !any ? 0.0 : p.vehicles[u].fixedCost;
        return true;
    }
    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        return detail::isPool(p, u) || m.empty() ? 0.0 : p.vehicles[u].fixedCost;
    }
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_VEHICLE_FIXED_COST_HPP
