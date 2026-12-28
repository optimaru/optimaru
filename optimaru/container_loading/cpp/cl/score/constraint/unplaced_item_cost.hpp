#ifndef CL_SCORE_CONSTRAINT_UNPLACED_ITEM_COST_HPP
#define CL_SCORE_CONSTRAINT_UNPLACED_ITEM_COST_HPP

#include "cl/score/constraint/common.hpp"

namespace cl {

// Items the decoder found no place for. Per container: the priorities of its unplaced items;
// optional ones count in optionalItemCost.
//
// An unplaced item stays in its list. The search moves it to another container or to another place
// in the order.
struct UnplacedItemCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit UnplacedItemCost(double weight = kDefaultWeight)
        : PackedConstraint("unplacedItemCost", weight, kDefaultLevel) {}

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (members.empty()) return 0.0;
        return static_cast<double>(unplacedCost(problem, packing(problem, unit, members)));
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_UNPLACED_ITEM_COST_HPP
