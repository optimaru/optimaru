#ifndef VRP_SCORE_CONSTRAINT_PROFILE_PREFERRED_VISIT_COST_HPP
#define VRP_SCORE_CONSTRAINT_PROFILE_PREFERRED_VISIT_COST_HPP

#include "vrp/score/constraint/profile_visit_table.hpp"

namespace vrp {

// Visits that some vehicle's profile entry prefers (ProfileVisits::preferredVisitIndices), served
// by a vehicle whose entry does not. Per vehicle: the number of such visits. Unassigned visits do
// not count.
//
// The weight of 600, against 1 per driving second of travelTimeCost, makes another vehicle take
// such a visit only when that saves more than ten minutes of driving. The Python bindings refuse a
// selection without this component on a plan with preferred visits (withAlwaysOnConstraints in
// constraints.hpp).
struct ProfilePreferredVisitCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 600.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ProfilePreferredVisitCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("profilePreferredVisitCost", weight, kDefaultLevel) {}

    void on_reset(const VehicleRoutePlan& plan) override {
        table_.build(plan, detail::ProfileVisitTable::Kind::Unmatched);
        PerVehicleConstraint::on_reset(plan);  // the scope reads table_
    }

    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (!table_.active() || detail::isPool(p, u)) return 0.0;
        return table_.count(u, m);
    }

    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const VehicleRoutePlan& p, int u, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        out = !table_.active() || detail::isPool(p, u) ? 0.0 : table_.count(u, pieces, count);
        return true;
    }

protected:
    bool costsNothingOn(const Vehicle& /*vehicle*/) const override { return !table_.active(); }

private:
    detail::ProfileVisitTable table_;
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_PROFILE_PREFERRED_VISIT_COST_HPP
