#ifndef TA_SCORE_CONSTRAINT_UNASSIGNED_TASKS_COST_HPP
#define TA_SCORE_CONSTRAINT_UNASSIGNED_TASKS_COST_HPP

#include "ta/score/constraint/common.hpp"

namespace ta {

// Tasks in no employee's list. One total: their number, reported as soft0. Medium folds in below
// hard (kMediumFold), so a missing skill always counts more. Global, because an unassigned task is
// in no unit. It keeps each list's size, so a changed list costs O(1).
struct UnassignedTasksCost final : TaGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit UnassignedTasksCost(double weight = kDefaultWeight)
        : TaGlobalConstraint("unassignedTasksCost", weight, kDefaultLevel) {}
    void reset(const TaskAssigningSolution& solution,
               const std::vector<std::vector<int>>& members_per_unit) override {
        taskCount_ = static_cast<std::int64_t>(solution.tasks.size());
        sizes_.assign(members_per_unit.size(), 0);
        assigned_ = 0;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            sizes_[unit] = static_cast<std::int64_t>(members_per_unit[unit].size());
            assigned_ += sizes_[unit];
        }
    }
    void on_unit_changed(const TaskAssigningSolution& /*solution*/, int unit,
                         const std::vector<int>& members) override {
        const std::int64_t size = static_cast<std::int64_t>(members.size());
        assigned_ += size - sizes_[unit];
        sizes_[unit] = size;
    }
    double cost() const override { return static_cast<double>(taskCount_ - assigned_); }

    // A preview counts the candidate lists' sizes in place of the current ones.
    bool supports_preview() const override { return true; }
    double preview_cost(const TaskAssigningSolution& /*solution*/,
                        const optimaru::PreviewedUnit* changes, int count) const override {
        std::int64_t assigned = assigned_;
        for (int i = 0; i < count; ++i) {
            assigned +=
                    static_cast<std::int64_t>(changes[i].members->size()) - sizes_[changes[i].unit];
        }
        return static_cast<double>(taskCount_ - assigned);
    }
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_preview_cost(const TaskAssigningSolution& /*solution*/,
                                const optimaru::PreviewedUnit* changes, int count,
                                double& out) const override {
        std::int64_t assigned = assigned_;
        for (int i = 0; i < count; ++i) {
            std::int64_t size = 0;
            for (int p = 0; p < changes[i].piece_count; ++p) size += changes[i].pieces[p].size();
            assigned += size - sizes_[changes[i].unit];
        }
        out = static_cast<double>(taskCount_ - assigned);
        return true;
    }

private:
    std::int64_t taskCount_ = 0;
    std::int64_t assigned_ = 0;
    std::vector<std::int64_t> sizes_;  // per unit: current list size
};

}  // namespace ta

#endif  // TA_SCORE_CONSTRAINT_UNASSIGNED_TASKS_COST_HPP
