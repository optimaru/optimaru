#ifndef OP_CONSTRAINTS_HPP
#define OP_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "op/score/constraint/common.hpp"
#include "op/score/constraint/distance_from_last_pick_task_to_path_origin_cost.hpp"
#include "op/score/constraint/distance_from_previous_pick_task_cost.hpp"
#include "op/score/constraint/order_split_by_trolley_cost.hpp"
#include "op/score/constraint/trolley_capacity_cost.hpp"

namespace op {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("distanceFromLastPickTaskToPathOriginCost", 2)
//         .drop("distanceFromPreviousPickTaskCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<TrolleyCapacityCost>();
    assembly.emplace<DistanceFromPreviousPickTaskCost>();
    assembly.emplace<DistanceFromLastPickTaskToPathOriginCost>();
    assembly.emplace<OrderSplitByTrolleyCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace op

#endif  // OP_CONSTRAINTS_HPP
