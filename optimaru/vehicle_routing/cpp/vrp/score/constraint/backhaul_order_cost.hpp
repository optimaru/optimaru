#ifndef VRP_SCORE_CONSTRAINT_BACKHAUL_ORDER_COST_HPP
#define VRP_SCORE_CONSTRAINT_BACKHAUL_ORDER_COST_HPP

#include <cstdint>
#include <vector>

#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Backhauls served before a delivery of their trip on a vehicle with Vehicle::backhaulsLast. Per
// vehicle: the pairs (backhaul, delivery) of one trip with the backhaul first. A delivery is a
// visit with Visit::deliversDepotLoad; a reload stop starts a new trip. Pairs, so that every step
// of a backhaul towards the end of its trip lowers the cost.
struct BackhaulOrderCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit BackhaulOrderCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("backhaulOrderCost", weight, kDefaultLevel) {}

    void on_reset(const VehicleRoutePlan& plan) override {
        active_ = plan.hasBackhauls() && plan.hasBackhaulsLast();
        PerVehicleConstraint::on_reset(plan);  // the scope reads active_
    }

    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (!active_ || detail::isPool(p, u)) return 0;
        if (!p.vehicles[static_cast<std::size_t>(u)].backhaulsLast) return 0;
        std::int64_t reversed = 0;
        std::int64_t backhauls = 0;  // served so far in this trip
        for (int index : m) {
            const Visit& visit = p.visits[static_cast<std::size_t>(index)];
            if (visit.reload) {
                backhauls = 0;
            } else if (visit.backhaul) {
                ++backhauls;
            } else if (visit.deliversDepotLoad()) {
                reversed += backhauls;
            }
        }
        return static_cast<double>(reversed);
    }

    // Costs nothing on a plan without backhauls on such a vehicle; else a preview costs the
    // written-out route. Asked after on_reset().
    bool supports_piecewise_preview() const override { return !active_; }
    bool piecewise_cost(const VehicleRoutePlan& /*plan*/, int /*unit*/,
                        const optimaru::ListPiece* /*pieces*/, int /*count*/,
                        double& out) const override {
        if (active_) return false;
        out = 0.0;
        return true;
    }

protected:
    bool costsNothingOn(const Vehicle& vehicle) const override {
        return !active_ || !vehicle.backhaulsLast;
    }

private:
    bool active_ = false;  // some visit is a backhaul and some vehicle keeps them last
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_BACKHAUL_ORDER_COST_HPP
