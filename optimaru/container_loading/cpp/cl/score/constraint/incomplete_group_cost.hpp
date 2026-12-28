#ifndef CL_SCORE_CONSTRAINT_INCOMPLETE_GROUP_COST_HPP
#define CL_SCORE_CONSTRAINT_INCOMPLETE_GROUP_COST_HPP

#include <algorithm>
#include <cstdint>

#include "cl/score/constraint/common.hpp"

namespace cl {

// Groups loaded in part. Global: over the groups with allOrNone, the smaller of the items placed
// and the items left out.
//
// Meant for optional items: a required item left out counts here and in unplacedItemCost.
struct IncompleteGroupCost final : detail::PlacedGroupConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit IncompleteGroupCost(double weight = kDefaultWeight)
        : PlacedGroupConstraint("incompleteGroupCost", weight, kDefaultLevel) {}

    bool flagged(const ContainerLoadingProblem& problem, int group) const override {
        return problem.groupAllOrNone[static_cast<std::size_t>(group)] != 0;
    }
    std::int64_t groupCost(int listed, int placed, int /*holders*/) const override {
        return std::min(placed, listed - placed);
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_INCOMPLETE_GROUP_COST_HPP
