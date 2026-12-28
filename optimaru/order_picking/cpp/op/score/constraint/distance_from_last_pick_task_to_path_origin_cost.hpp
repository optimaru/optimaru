#ifndef OP_SCORE_CONSTRAINT_DISTANCE_FROM_LAST_PICK_TASK_TO_PATH_ORIGIN_COST_HPP
#define OP_SCORE_CONSTRAINT_DISTANCE_FROM_LAST_PICK_TASK_TO_PATH_ORIGIN_COST_HPP

#include "op/score/constraint/common.hpp"

namespace op {

// The walk back. Per trolley: the meters from its last pick to its start; 0 for an empty trolley.
struct DistanceFromLastPickTaskToPathOriginCost final
    : detail::TrolleyLoadsConstraint<DistanceFromLastPickTaskToPathOriginCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit DistanceFromLastPickTaskToPathOriginCost(double weight = kDefaultWeight)
        : detail::TrolleyLoadsConstraint<DistanceFromLastPickTaskToPathOriginCost>(
                  "distanceFromLastPickTaskToPathOriginCost", weight, kDefaultLevel) {}
    static std::int64_t of(const Trolley& /*trolley*/, const detail::TrolleyLoads::Totals& totals) {
        return totals.back;
    }
};

}  // namespace op

#endif  // OP_SCORE_CONSTRAINT_DISTANCE_FROM_LAST_PICK_TASK_TO_PATH_ORIGIN_COST_HPP
