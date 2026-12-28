#ifndef CL_SCORE_CONSTRAINT_CONTAINER_WEIGHT_COST_HPP
#define CL_SCORE_CONSTRAINT_CONTAINER_WEIGHT_COST_HPP

#include <cstdint>

#include "cl/score/constraint/common.hpp"

namespace cl {

// Weight above a container's maxWeight. Per container: max(0, the weight of its list - maxWeight).
// Counts items without a place too, except optional ones: those are out of the load. Without
// optional items it needs no decode.
struct ContainerWeightCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ContainerWeightCost(double weight = kDefaultWeight)
        : PackedConstraint("containerWeightCost", weight, kDefaultLevel) {}

    // `left` is the weight of the list's unplaced optional items.
    static std::int64_t excess(const ContainerLoadingProblem& problem, int unit,
                               const std::vector<int>& members, std::int64_t left = 0) {
        const Container& container = problem.containers[static_cast<std::size_t>(unit)];
        if (!container.maxWeight) return 0;
        std::int64_t weight = -left;
        for (int item : members) weight += problem.items[static_cast<std::size_t>(item)].weight;
        return weight > *container.maxWeight ? weight - *container.maxWeight : 0;
    }

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (!problem.anyOptional || members.empty())
            return static_cast<double>(excess(problem, unit, members));
        const Container& container = problem.containers[static_cast<std::size_t>(unit)];
        if (!container.maxWeight) return 0.0;
        return static_cast<double>(
                excess(problem, unit, members,
                       unplacedOptionalWeight(problem, packing(problem, unit, members))));
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_CONTAINER_WEIGHT_COST_HPP
