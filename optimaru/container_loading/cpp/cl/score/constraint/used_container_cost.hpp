#ifndef CL_SCORE_CONSTRAINT_USED_CONTAINER_COST_HPP
#define CL_SCORE_CONSTRAINT_USED_CONTAINER_COST_HPP

#include "cl/score/constraint/common.hpp"

namespace cl {

// What the containers in use cost. Per container: its `cost` when it has a placed item, else 0.
struct UsedContainerCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit UsedContainerCost(double weight = kDefaultWeight)
        : PackedConstraint("usedContainerCost", weight, kDefaultLevel) {}

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (members.empty()) return 0.0;
        return packing(problem, unit, members).boxes.empty()
                       ? 0.0
                       : problem.containers[static_cast<std::size_t>(unit)].cost;
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_USED_CONTAINER_COST_HPP
