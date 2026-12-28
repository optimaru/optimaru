#ifndef TS_CONSTRAINTS_HPP
#define TS_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "ts/score/constraint/assignment_count_imbalance_cost.hpp"
#include "ts/score/constraint/common.hpp"
#include "ts/score/constraint/confrontation_count_imbalance_cost.hpp"
#include "ts/score/constraint/team_conflict_cost.hpp"
#include "ts/score/constraint/team_unavailability_cost.hpp"

namespace ts {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("confrontationCountImbalanceCost", 2)
//         .drop("assignmentCountImbalanceCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<TeamConflictCost>();
    assembly.emplace<TeamUnavailabilityCost>();
    assembly.emplace<AssignmentCountImbalanceCost>();
    assembly.emplace<ConfrontationCountImbalanceCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace ts

#endif  // TS_CONSTRAINTS_HPP
