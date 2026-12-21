#ifndef PJS_CONSTRAINTS_HPP
#define PJS_CONSTRAINTS_HPP

// ---------------------------------------------------------------------------
// Constraint plugins — umbrella header
// ---------------------------------------------------------------------------
// One component per file under score/constraint/; common.hpp holds what all of them
// need (the calculator aliases, the date-chain derivation and the
// whole-schedule global base) and carries the pattern's documentation.
//
// Adding a component is a file plus an include here (and an `emplace` in
// defaultConstraints() below when it belongs to the default assembly).

#include "pjs/score/constraint/common.hpp"
#include "pjs/score/constraint/makespan_cost.hpp"
#include "pjs/score/constraint/non_renewable_resource_capacity_cost.hpp"
#include "pjs/score/constraint/project_delay_cost.hpp"
#include "pjs/score/constraint/renewable_resource_capacity_cost.hpp"

namespace pjs {

// ---------------------------------------------------------------------------
// Standard assembly
// ---------------------------------------------------------------------------
// The full constraint set at the components' default weights and levels
// (kDefaultWeight / kDefaultLevel; constraint_info() reads them off this
// assembly). It scores bit-for-bit like ScoreCalculator::score and
// the monolithic incremental calculator.
//
// `defaultConstraints()` hands the whole set back as a ConstraintAssembly,
// so a caller states only what differs from it:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("nonRenewableResourceCapacityCost", 2)
//         .drop("renewableResourceCapacityCost")
//         .into(calc);
//
// `addDefaultConstraints(calc)` is the same set poured straight into a
// calculator, for callers that change nothing.
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<NonRenewableResourceCapacityCost>();
    assembly.emplace<RenewableResourceCapacityCost>();
    assembly.emplace<ProjectDelayCost>();
    assembly.emplace<MakespanCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace pjs

#endif  // PJS_CONSTRAINTS_HPP
