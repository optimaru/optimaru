#ifndef BP_CONSTRAINTS_HPP
#define BP_CONSTRAINTS_HPP

// ---------------------------------------------------------------------------
// Constraint plugins — umbrella header
// ---------------------------------------------------------------------------
// One component per file under score/constraint/, named after its struct
// (BinCapacityCost -> score/constraint/bin_capacity_cost.hpp); common.hpp holds
// what all of them need (the calculator aliases and the "prepare() has run"
// guard) and carries the pattern's documentation.
//
// Adding a component is a file plus a line here (and a line in
// defaultConstraints below when it belongs to the default assembly).

#include "bp/score/constraint/bin_capacity_cost.hpp"
#include "bp/score/constraint/color_conflict_cost.hpp"
#include "bp/score/constraint/common.hpp"
#include "bp/score/constraint/item_conflict_cost.hpp"
#include "bp/score/constraint/load_balance_cost.hpp"
#include "bp/score/constraint/used_bins_cost.hpp"

namespace bp {

// ---------------------------------------------------------------------------
// Standard assembly
// ---------------------------------------------------------------------------
// Every component at its own defaults:
//
//   binCapacityCost     hard, weight 1
//   colorConflictCost   hard, weight 1
//   itemConflictCost    hard, weight 1
//   loadBalanceCost     soft, weight 0   (opt-in)
//   usedBinsCost        soft, weight 1   (global: the bin count)
//
// This assembly scores bit for bit like ScoreCalculator::score (both read
// the same kDefaultWeight constants), and every solve searches on it or the
// caller's. It is also the domain's constraint catalog: constraint_info()
// reads the defaults off it, so they live in the component constructors and
// nowhere else. The problem carries no weights, so a weight comes only from
// the assembly.
//
// `defaultConstraints()` hands the whole set back as a ConstraintAssembly, so
// a caller states only what differs from it:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("usedBinsCost", 4)
//         .soft("binCapacityCost")
//         .drop("colorConflictCost")
//         .into(calc);
//
// `addDefaultConstraints(calc)` is the same set poured straight into a
// calculator, for callers that change nothing.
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
