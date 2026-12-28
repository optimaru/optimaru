#ifndef CL_SCORE_CONSTRAINT_SINGLE_CONTAINER_COST_HPP
#define CL_SCORE_CONSTRAINT_SINGLE_CONTAINER_COST_HPP

#include <cstdint>

#include "cl/score/constraint/common.hpp"

namespace cl {

// Groups that must ship in one container but are in several. Global: over the groups with
// singleContainer, the containers with a placed item of the group, beyond the first. groupSplitCost
// counts by the lists instead, and for every group.
struct SingleContainerCost final : detail::PlacedGroupConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit SingleContainerCost(double weight = kDefaultWeight)
        : PlacedGroupConstraint("singleContainerCost", weight, kDefaultLevel) {}

    bool flagged(const ContainerLoadingProblem& problem, int group) const override {
        return problem.groupSingleContainer[static_cast<std::size_t>(group)] != 0;
    }
    std::int64_t groupCost(int /*listed*/, int /*placed*/, int holders) const override {
        return holders > 1 ? holders - 1 : 0;
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_SINGLE_CONTAINER_COST_HPP
