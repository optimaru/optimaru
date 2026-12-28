#ifndef MC_CONSTRAINTS_HPP
#define MC_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "mc/score/constraint/common.hpp"
#include "mc/score/constraint/cut_weight_cost.hpp"
#include "mc/score/constraint/different_partition_pairs_cost.hpp"
#include "mc/score/constraint/fixed_partition_cost.hpp"
#include "mc/score/constraint/partition_imbalance_cost.hpp"
#include "mc/score/constraint/partition_size_bounds_cost.hpp"
#include "mc/score/constraint/same_partition_pairs_cost.hpp"

namespace mc {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("partitionImbalanceCost", 1)
//         .soft("partitionSizeBoundsCost")
//         .drop("fixedPartitionCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<FixedPartitionCost>();
    assembly.emplace<SamePartitionPairsCost>();
    assembly.emplace<DifferentPartitionPairsCost>();
    assembly.emplace<PartitionSizeBoundsCost>();
    assembly.emplace<PartitionImbalanceCost>();
    assembly.emplace<CutWeightCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace mc

#endif  // MC_CONSTRAINTS_HPP
