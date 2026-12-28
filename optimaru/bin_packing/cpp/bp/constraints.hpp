#ifndef BP_CONSTRAINTS_HPP
#define BP_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "bp/score/constraint/bin_capacity_cost.hpp"
#include "bp/score/constraint/color_conflict_cost.hpp"
#include "bp/score/constraint/common.hpp"
#include "bp/score/constraint/item_conflict_cost.hpp"
#include "bp/score/constraint/load_balance_cost.hpp"
#include "bp/score/constraint/used_bins_cost.hpp"

namespace bp {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("usedBinsCost", 4)
//         .soft("binCapacityCost")
//         .drop("colorConflictCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<BinCapacityCost>();
    assembly.emplace<ColorConflictCost>();
    assembly.emplace<ItemConflictCost>();
    assembly.emplace<LoadBalanceCost>();
    assembly.emplace<UsedBinsCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace bp

#endif  // BP_CONSTRAINTS_HPP
