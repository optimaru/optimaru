#ifndef QAP_CONSTRAINTS_HPP
#define QAP_CONSTRAINTS_HPP

// ---------------------------------------------------------------------------
// Constraint plugins — umbrella header
// ---------------------------------------------------------------------------
// One component per file under score/constraint/, named after its struct
// (PinnedAssignmentsCost -> score/constraint/pinned_assignments_cost.hpp);
// common.hpp holds what all of them need (the calculator aliases, the
// "prepare() has run" guard, the member-change global base) and carries the
// pattern's documentation. Adding a component is a file plus a line here (and
// a line in defaultConstraints below when it belongs to the default assembly).

#include "qap/score/constraint/assignment_cost.hpp"
#include "qap/score/constraint/common.hpp"
#include "qap/score/constraint/flow_distance_cost.hpp"
#include "qap/score/constraint/forbidden_assignments_cost.hpp"
#include "qap/score/constraint/location_capacity_cost.hpp"
#include "qap/score/constraint/pinned_assignments_cost.hpp"

namespace qap {

// ---------------------------------------------------------------------------
// Standard assembly
// ---------------------------------------------------------------------------
// Every component at its own defaults, in catalog (list_constraints()) order:
//
//   pinnedAssignmentsCost      hard, weight 1   (unit = location)
//   forbiddenAssignmentsCost   hard, weight 1   (unit = location)
//   locationCapacityCost       hard, weight 1   (unit = location)
//   assignmentCost             soft, weight 1   (global)
//   flowDistanceCost           soft, weight 1   (global)
//
// This assembly scores bit-for-bit like ScoreCalculator::score, the full
// recompute (both read the same kDefaultWeight constants). A solve without
// picks searches on it. It is also the domain's constraint catalog: constraint_info()
// reads the defaults off it, so they live in the component constructors and
// nowhere else. It needs no problem to build.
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
