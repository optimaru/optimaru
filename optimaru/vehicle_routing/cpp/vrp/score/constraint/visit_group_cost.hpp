#ifndef VRP_SCORE_CONSTRAINT_VISIT_GROUP_COST_HPP
#define VRP_SCORE_CONSTRAINT_VISIT_GROUP_COST_HPP

#include <vector>

#include "optimaru/score/constraint/group_placement.hpp"
#include "vrp/score/constraint/common.hpp"

namespace vrp {

// Visit groups (Visit::groupIndex) split over several vehicles, or between a vehicle and the
// unassigned visits. One total: the visits that are not where most of their group is. A group split
// 2 + 1 costs 1, one over three places 2, so every visit that joins the others lowers the cost by 1
// and single-visit moves can repair a group. optimaru::GroupPlacement does the counting and answers
// the previews.
struct VisitGroupCost final : VrpGlobalConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit VisitGroupCost(double weight = kDefaultWeight)
        : VrpGlobalConstraint("visitGroupCost", weight, kDefaultLevel) {}

    void reset(const VehicleRoutePlan& plan,
               const std::vector<std::vector<int>>& members_per_unit) override {
        std::vector<int> groupOf(plan.visits.size(), -1);
        for (std::size_t v = 0; v < plan.visits.size(); ++v) groupOf[v] = plan.visits[v].groupIndex;
        // The vehicles are the places; the list after them is "on no vehicle".
        placement_.reset(groupOf, members_per_unit, static_cast<int>(plan.vehicles.size()));
    }

    void on_unit_changed(const VehicleRoutePlan& /*plan*/, int unit,
                         const std::vector<int>& members) override {
        placement_.on_list_changed(unit, members);
    }

    double cost() const override { return static_cast<double>(placement_.apart()); }

    bool costs_nothing() const override { return placement_.empty(); }

    bool supports_preview() const override { return true; }
    double preview_cost(const VehicleRoutePlan& /*plan*/, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        return static_cast<double>(placement_.preview(changes, count));
    }
    // Costs nothing on a plan without groups; else preview_cost() above reads the candidate
    // members.
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_preview_cost(const VehicleRoutePlan& /*plan*/,
                                const optimaru::PreviewedUnit* /*changes*/, int /*count*/,
                                double& out) const override {
        if (!placement_.empty()) return false;
        out = 0.0;
        return true;
    }

private:
    optimaru::GroupPlacement placement_;
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_VISIT_GROUP_COST_HPP
