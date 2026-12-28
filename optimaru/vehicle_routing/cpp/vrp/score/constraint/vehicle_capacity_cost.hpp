#ifndef VRP_SCORE_CONSTRAINT_VEHICLE_CAPACITY_COST_HPP
#define VRP_SCORE_CONSTRAINT_VEHICLE_CAPACITY_COST_HPP

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// Overload. Per vehicle: max(0, load - capacity). The load is the summed demand, previewed in
// O(pieces) from the shared sums. On a plan with pickups, backhauls or reload stops it is the most
// the route carries at any one point (detail::PeakLoad), and a preview writes the route out.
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
    // A peak is no sum over the pieces. Asked after on_reset().
    bool supports_piecewise_preview() const override { return !profile_; }
    int preview_term() const override {
        return profile_ ? -1 : detail::RouteSumsContext::kCapacityTerm;
    }

    bool piecewise_cost(const VehicleRoutePlan& plan, int unit, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        if (profile_) return false;
        if (detail::isPool(plan, unit)) {
            out = 0.0;
            return true;
        }
        out = static_cast<double>(sums_->capacityOver(unit, pieces, count));
        return true;
    }

    double cost(const VehicleRoutePlan& plan, int unit,
                const std::vector<int>& members) const override {
        if (detail::isPool(plan, unit)) return 0.0;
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

#endif  // VRP_SCORE_CONSTRAINT_VEHICLE_CAPACITY_COST_HPP
