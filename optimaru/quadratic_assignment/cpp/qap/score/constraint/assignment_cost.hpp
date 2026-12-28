#ifndef QAP_SCORE_CONSTRAINT_ASSIGNMENT_COST_HPP
#define QAP_SCORE_CONSTRAINT_ASSIGNMENT_COST_HPP

#include "qap/score/constraint/common.hpp"

namespace qap {

// The direct cost of the placements. One total: the sum over assigned facilities f of
// assignment_costs[f][location of f], 0 without a matrix. O(1) per change.
//
// Entries may be negative, and so may the total (a bonus). With a negative entry the constraint
// cannot be hard (SignedCostLevelError): a negative hard total would cancel a violation elsewhere.
struct AssignmentCost final : QapMemberChangeGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit AssignmentCost(double weight = kDefaultWeight)
        : QapMemberChangeGlobalConstraint("assignmentCost", weight, kDefaultLevel) {}
    void reset(const QuadraticAssignmentProblem& problem,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(problem);
        total_ = 0;
        for (std::size_t location = 0; location < members_per_unit.size(); ++location) {
            for (int facility : members_per_unit[location])
                total_ += problem.directCostOf(facility, static_cast<int>(location));
        }
    }
    void on_member_changed(const QuadraticAssignmentProblem& problem, int unit,
                           const std::vector<int>& /*members*/, int entity, bool joined) override {
        const std::int64_t cost = problem.directCostOf(entity, unit);
        total_ += joined ? cost : -cost;
    }
    double cost() const override { return static_cast<double>(total_); }
    bool raw_cost_can_be_negative(const QuadraticAssignmentProblem& problem) const override {
        return detail::hasNegative(problem.assignmentCosts);
    }

private:
    std::int64_t total_ = 0;
};

}  // namespace qap

#endif  // QAP_SCORE_CONSTRAINT_ASSIGNMENT_COST_HPP
