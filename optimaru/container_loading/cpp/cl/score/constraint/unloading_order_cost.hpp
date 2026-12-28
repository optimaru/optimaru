#ifndef CL_SCORE_CONSTRAINT_UNLOADING_ORDER_COST_HPP
#define CL_SCORE_CONSTRAINT_UNLOADING_ORDER_COST_HPP

#include "cl/score/constraint/common.hpp"

namespace cl {

// Items in the way of one that leaves earlier. Per container: the pairs (a, b) of placed items
// where b leaves later and is between a and the door or above it (unloadingBlocks). Items without
// an unloadOrder are not counted.
struct UnloadingOrderCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit UnloadingOrderCost(double weight = kDefaultWeight)
        : PackedConstraint("unloadingOrderCost", weight, kDefaultLevel) {}

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (!problem.anyUnloadOrder || members.empty()) return 0.0;
        return static_cast<double>(unloadingBlocks(problem, packing(problem, unit, members)));
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_UNLOADING_ORDER_COST_HPP
