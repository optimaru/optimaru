#ifndef PDP_SCORE_CONSTRAINT_REQUEST_GROUP_COST_HPP
#define PDP_SCORE_CONSTRAINT_REQUEST_GROUP_COST_HPP

#include <vector>

#include "optimaru/score/constraint/group_placement.hpp"
#include "pdp/score/constraint/common.hpp"

namespace pdp {

// Request groups (Delivery::groupIndex) split over several vehicles, or between a vehicle and the
// unassigned requests. One total: the requests that are not where most of their group is. A request
// is where its pickup is. A group split 2 + 1 costs 1, one over three places 2, so every request
// that joins the others lowers the cost by 1. optimaru::GroupPlacement does the counting, over the
// pickups.
//
// A request whose own two stops are apart is pairedRequestCost or sameVehicleCost.
struct RequestGroupCost final : PdpGlobalConstraint {
    static constexpr double kDefaultWeight = static_cast<double>(ScoreCalculator::kCouplingPenalty);
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RequestGroupCost(double weight = kDefaultWeight)
        : PdpGlobalConstraint("requestGroupCost", weight, kDefaultLevel) {}

    void reset(const PdpRoutePlan& plan,
               const std::vector<std::vector<int>>& members_per_unit) override {
        std::vector<int> groupOf(plan.nodes.size(), -1);
        for (const Delivery& delivery : plan.deliveries) {
            if (delivery.groupIndex >= 0)
                groupOf[static_cast<std::size_t>(delivery.pickupNodeIndex)] = delivery.groupIndex;
        }
        // The vehicles are the places; the list after them is "on no vehicle".
        placement_.reset(groupOf, members_per_unit, static_cast<int>(plan.vehicles.size()));
    }

    void on_unit_changed(const PdpRoutePlan& /*plan*/, int unit,
                         const std::vector<int>& members) override {
        placement_.on_list_changed(unit, members);
    }

    double cost() const override { return static_cast<double>(placement_.apart()); }

    bool costs_nothing() const override { return placement_.empty(); }

    bool supports_preview() const override { return true; }
    double preview_cost(const PdpRoutePlan& /*plan*/, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        return static_cast<double>(placement_.preview(changes, count));
    }
    // Costs nothing on a plan without groups; else preview_cost() above reads the candidate
    // members.
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_preview_cost(const PdpRoutePlan& /*plan*/,
                                const optimaru::PreviewedUnit* /*changes*/, int /*count*/,
                                double& out) const override {
        if (!placement_.empty()) return false;
        out = 0.0;
        return true;
    }

private:
    optimaru::GroupPlacement placement_;
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_REQUEST_GROUP_COST_HPP
