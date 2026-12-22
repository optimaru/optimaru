#ifndef OP_SCORE_CONSTRAINT_DISTANCE_FROM_PREVIOUS_PICK_TASK_COST_HPP
#define OP_SCORE_CONSTRAINT_DISTANCE_FROM_PREVIOUS_PICK_TASK_COST_HPP

#include "op/score/constraint/common.hpp"

namespace op {

// Soft, weight 1: distanceFromPreviousPickTaskCost — the walk from each pick
// to the next one, with the trolley's own parking spot standing in as the
// "previous" location of the first pick. Raw cost per trolley = the summed
// warehouse distance (m) start -> first pick -> ... -> last pick, without the
// return leg; 0 for an empty trolley (or picks all on its parking spot).
struct DistanceFromPreviousPickTaskCost final
    : detail::TrolleyLoadsConstraint<DistanceFromPreviousPickTaskCost> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit DistanceFromPreviousPickTaskCost(double weight = kDefaultWeight)
        : detail::TrolleyLoadsConstraint<DistanceFromPreviousPickTaskCost>(
                  "distanceFromPreviousPickTaskCost", weight, kDefaultLevel) {}
    static std::int64_t of(const Trolley& /*trolley*/, const detail::TrolleyLoads::Totals& totals) {
        return totals.outbound;
    }
};

}  // namespace op

#endif  // OP_SCORE_CONSTRAINT_DISTANCE_FROM_PREVIOUS_PICK_TASK_COST_HPP
