#ifndef QAP_SCORE_CONSTRAINT_PINNED_ASSIGNMENTS_COST_HPP
#define QAP_SCORE_CONSTRAINT_PINNED_ASSIGNMENTS_COST_HPP

#include "qap/score/constraint/common.hpp"

namespace qap {

// Fixed placements that are not kept. Per location: 1 when it is fixed to a facility that is not
// there (also when it is empty), else 0. Two locations fixed to the same facility cost at least 1.
// The delta is -1 for the fixed facility and 0 for any other.
struct PinnedAssignmentsCost final : QapUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit PinnedAssignmentsCost(double weight = kDefaultWeight)
        : QapUnitConstraint("pinnedAssignmentsCost", weight, kDefaultLevel) {}
    void on_reset(const QuadraticAssignmentProblem& problem) override {
        detail::requirePrepared(problem);
        scope_ = &problem.fixedLocations;
    }
    double cost(const QuadraticAssignmentProblem& problem, int unit,
                const std::vector<int>& members) const override {
        const int pinned = problem.fixedFacilityOf[unit];
        if (pinned < 0) return 0.0;
        for (int facility : members) {
            if (facility == pinned) return 0.0;
        }
        return 1.0;
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const QuadraticAssignmentProblem& problem, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return entity == problem.fixedFacilityOf[unit] ? -1.0 : 0.0;
    }
    const std::vector<int>* scoped_units() const override { return scope_; }

private:
    const std::vector<int>* scope_ = nullptr;
};

}  // namespace qap

#endif  // QAP_SCORE_CONSTRAINT_PINNED_ASSIGNMENTS_COST_HPP
