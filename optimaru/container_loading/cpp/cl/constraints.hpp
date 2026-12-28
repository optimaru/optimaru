#ifndef CL_CONSTRAINTS_HPP
#define CL_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "cl/score/constraint/axle_load_cost.hpp"
#include "cl/score/constraint/balance_limit_cost.hpp"
#include "cl/score/constraint/common.hpp"
#include "cl/score/constraint/container_weight_cost.hpp"
#include "cl/score/constraint/group_split_cost.hpp"
#include "cl/score/constraint/incomplete_group_cost.hpp"
#include "cl/score/constraint/load_balance_cost.hpp"
#include "cl/score/constraint/optional_item_cost.hpp"
#include "cl/score/constraint/segregation_cost.hpp"
#include "cl/score/constraint/shipping_cost.hpp"
#include "cl/score/constraint/single_container_cost.hpp"
#include "cl/score/constraint/stacking_load_cost.hpp"
#include "cl/score/constraint/stacking_rule_cost.hpp"
#include "cl/score/constraint/stop_zone_cost.hpp"
#include "cl/score/constraint/unloading_order_cost.hpp"
#include "cl/score/constraint/unplaced_item_cost.hpp"
#include "cl/score/constraint/used_container_cost.hpp"
#include "cl/score/constraint/used_length_cost.hpp"

namespace cl {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("usedLengthCost", 0.001)
//         .drop("groupSplitCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<UnplacedItemCost>();
    assembly.emplace<ContainerWeightCost>();
    assembly.emplace<StackingLoadCost>();
    assembly.emplace<StackingRuleCost>();
    assembly.emplace<UnloadingOrderCost>();
    assembly.emplace<StopZoneCost>();
    assembly.emplace<BalanceLimitCost>();
    assembly.emplace<SegregationCost>();
    assembly.emplace<AxleLoadCost>();
    assembly.emplace<UsedContainerCost>();
    assembly.emplace<OptionalItemCost>();
    assembly.emplace<UsedLengthCost>();
    assembly.emplace<LoadBalanceCost>();
    assembly.emplace<ShippingCost>();
    assembly.emplace<GroupSplitCost>();
    assembly.emplace<IncompleteGroupCost>();
    assembly.emplace<SingleContainerCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace cl

#endif  // CL_CONSTRAINTS_HPP
