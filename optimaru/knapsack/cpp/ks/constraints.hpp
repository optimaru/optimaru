#ifndef KS_CONSTRAINTS_HPP
#define KS_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "ks/score/constraint/common.hpp"
#include "ks/score/constraint/forbidden_items_cost.hpp"
#include "ks/score/constraint/item_dependency_cost.hpp"
#include "ks/score/constraint/knapsack_capacity_cost.hpp"
#include "ks/score/constraint/mandatory_items_cost.hpp"
#include "ks/score/constraint/resource_capacity_cost.hpp"
#include "ks/score/constraint/selected_value_cost.hpp"
#include "ks/score/constraint/selection_group_bounds_cost.hpp"

namespace ks {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("resourceCapacityCost", 4)
//         .soft("forbiddenItemsCost")
//         .drop("itemDependencyCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<KnapsackCapacityCost>();
    assembly.emplace<ResourceCapacityCost>();
    assembly.emplace<MandatoryItemsCost>();
    assembly.emplace<ForbiddenItemsCost>();
    assembly.emplace<SelectionGroupBoundsCost>();
    assembly.emplace<ItemDependencyCost>();
    assembly.emplace<SelectedValueCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace ks

#endif  // KS_CONSTRAINTS_HPP
