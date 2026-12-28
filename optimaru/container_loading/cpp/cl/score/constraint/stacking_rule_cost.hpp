#ifndef CL_SCORE_CONSTRAINT_STACKING_RULE_COST_HPP
#define CL_SCORE_CONSTRAINT_STACKING_RULE_COST_HPP

#include <cstddef>
#include <vector>

#include "cl/score/constraint/common.hpp"

namespace cl {

// Items standing on each other against a stacking rule, and columns taller than a maxStackLayers.
// Per container: the forbidden pairs plus the layers beyond the limits (stackingViolations).
// Evaluates nothing when no item can break a rule or a limit.
struct StackingRuleCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit StackingRuleCost(double weight = kDefaultWeight)
        : PackedConstraint("stackingRuleCost", weight, kDefaultLevel) {}

    void on_reset(const ContainerLoadingProblem& problem) override {
        PackedConstraint::on_reset(problem);
        scoped_.clear();
        if (problem.anyStackRule || problem.anyLayerLimit) {
            for (std::size_t c = 0; c < problem.containers.size(); ++c)
                scoped_.push_back(static_cast<int>(c));
        }
    }
    const std::vector<int>* scoped_units() const override { return &scoped_; }

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if ((!problem.anyStackRule && !problem.anyLayerLimit) || members.empty()) return 0.0;
        return static_cast<double>(stackingViolations(problem, packing(problem, unit, members)));
    }

private:
    std::vector<int> scoped_;
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_STACKING_RULE_COST_HPP
