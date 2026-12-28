#ifndef QAP_CONSTRAINTS_HPP
#define QAP_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "qap/score/constraint/assignment_cost.hpp"
#include "qap/score/constraint/common.hpp"
#include "qap/score/constraint/flow_distance_cost.hpp"
#include "qap/score/constraint/forbidden_assignments_cost.hpp"
#include "qap/score/constraint/location_capacity_cost.hpp"
#include "qap/score/constraint/pinned_assignments_cost.hpp"

namespace qap {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("flowDistanceCost", 4)
//         .soft("pinnedAssignmentsCost")
//         .drop("assignmentCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<PinnedAssignmentsCost>();
    assembly.emplace<ForbiddenAssignmentsCost>();
    assembly.emplace<LocationCapacityCost>();
    assembly.emplace<AssignmentCost>();
    assembly.emplace<FlowDistanceCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace qap

#endif  // QAP_CONSTRAINTS_HPP
