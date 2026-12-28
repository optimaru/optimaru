#ifndef BA_SCORE_CONSTRAINT_UNASSIGNED_STAYS_COST_HPP
#define BA_SCORE_CONSTRAINT_UNASSIGNED_STAYS_COST_HPP

#include "ba/score/constraint/common.hpp"

namespace ba {

// Stays without a bed. Evaluates "no bed" only: the nights of the stays on it. An unassigned stay
// (bed == -1) costs nothing.
//
// The weight is in units of the level in effect: 1 medium per night by default (the 10^9 comes from
// kMediumFold), 1 hard after hard(), 1 soft after soft().
struct UnassignedStaysCost final : PerStayConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit UnassignedStaysCost(double weight = kDefaultWeight)
        : PerStayConstraint("unassignedStaysCost", weight, kDefaultLevel) {}
    void on_reset(const BedPlan& plan) override {
        PerStayConstraint::on_reset(plan);
        sentinel_.assign(1, plan.noBedValue());
    }
    const std::vector<int>* scoped_units() const override { return &sentinel_; }
    double stayCost(const BedPlan& plan, int unit, int stayIndex) const override {
        if (unit != plan.noBedValue()) return 0.0;
        return static_cast<double>(plan.stays[stayIndex].nightCount());
    }

private:
    std::vector<int> sentinel_;
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_UNASSIGNED_STAYS_COST_HPP
