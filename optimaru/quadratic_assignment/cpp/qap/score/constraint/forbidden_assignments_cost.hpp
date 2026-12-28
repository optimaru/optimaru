#ifndef QAP_SCORE_CONSTRAINT_FORBIDDEN_ASSIGNMENTS_COST_HPP
#define QAP_SCORE_CONSTRAINT_FORBIDDEN_ASSIGNMENTS_COST_HPP

#include "qap/score/constraint/common.hpp"

namespace qap {

// Facilities at a forbidden location. Per location: the number of its facilities forbidden there, 0
// or 1 in a bijection. A repeated row counts once. The delta is one lookup.
struct ForbiddenAssignmentsCost final : QapUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ForbiddenAssignmentsCost(double weight = kDefaultWeight)
        : QapUnitConstraint("forbiddenAssignmentsCost", weight, kDefaultLevel) {}
    void on_reset(const QuadraticAssignmentProblem& problem) override {
        detail::requirePrepared(problem);
        scope_ = &problem.forbiddenLocations;
    }
    double cost(const QuadraticAssignmentProblem& problem, int unit,
                const std::vector<int>& members) const override {
        int count = 0;
        for (int facility : members) count += problem.isForbidden(facility, unit) ? 1 : 0;
        return static_cast<double>(count);
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const QuadraticAssignmentProblem& problem, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return problem.isForbidden(entity, unit) ? 1.0 : 0.0;
    }
    const std::vector<int>* scoped_units() const override { return scope_; }

private:
    const std::vector<int>* scope_ = nullptr;
};

}  // namespace qap

#endif  // QAP_SCORE_CONSTRAINT_FORBIDDEN_ASSIGNMENTS_COST_HPP
