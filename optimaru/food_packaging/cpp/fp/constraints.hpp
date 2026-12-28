#ifndef FP_CONSTRAINTS_HPP
#define FP_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "fp/score/constraint/after_ideal_end_time_cost.hpp"
#include "fp/score/constraint/common.hpp"
#include "fp/score/constraint/max_end_time_cost.hpp"
#include "fp/score/constraint/operator_cleaning_conflict_cost.hpp"
#include "fp/score/constraint/squared_makespan_cost.hpp"
#include "fp/score/constraint/unassigned_jobs_cost.hpp"

namespace fp {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("afterIdealEndTimeCost", 2)
//         .drop("maxEndTimeCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<MaxEndTimeCost>();
    assembly.emplace<OperatorCleaningConflictCost>();
    assembly.emplace<AfterIdealEndTimeCost>();
    assembly.emplace<UnassignedJobsCost>();
    assembly.emplace<SquaredMakespanCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace fp

#endif  // FP_CONSTRAINTS_HPP
