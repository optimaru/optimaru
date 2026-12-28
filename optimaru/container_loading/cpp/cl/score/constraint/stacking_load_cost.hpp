#ifndef CL_SCORE_CONSTRAINT_STACKING_LOAD_COST_HPP
#define CL_SCORE_CONSTRAINT_STACKING_LOAD_COST_HPP

#include "cl/score/constraint/common.hpp"

namespace cl {

// Weight on an item above its maxLoadOnTop. Per container: over the placed items with a limit, the
// excess, each rounded up to a whole unit (stackingExcess).
struct StackingLoadCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit StackingLoadCost(double weight = kDefaultWeight)
        : PackedConstraint("stackingLoadCost", weight, kDefaultLevel) {}

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (!problem.anyLoadLimit || members.empty()) return 0.0;
        return static_cast<double>(stackingExcess(problem, packing(problem, unit, members)));
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_STACKING_LOAD_COST_HPP
