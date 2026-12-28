#ifndef FAB_CONSTRAINTS_HPP
#define FAB_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file with its formula for one unit, a Term, its
// unit in the evaluator and in rawCostsOf (fab/score/calculation/), an include here and, for the
// default set, a line in defaultConstraints() below.

#include "fab/score/constraint/auxiliary_resource_capacity_cost.hpp"
#include "fab/score/constraint/auxiliary_resource_unavailability_cost.hpp"
#include "fab/score/constraint/batch_capacity_cost.hpp"
#include "fab/score/constraint/batch_family_conflict_cost.hpp"
#include "fab/score/constraint/common.hpp"
#include "fab/score/constraint/cycle_time_cost.hpp"
#include "fab/score/constraint/lot_route_precedence_cost.hpp"
#include "fab/score/constraint/machine_capacity_cost.hpp"
#include "fab/score/constraint/machine_eligibility_cost.hpp"
#include "fab/score/constraint/machine_load_imbalance_cost.hpp"
#include "fab/score/constraint/machine_preference_cost.hpp"
#include "fab/score/constraint/machine_unavailability_cost.hpp"
#include "fab/score/constraint/makespan_cost.hpp"
#include "fab/score/constraint/max_cycle_time_cost.hpp"
#include "fab/score/constraint/max_queue_time_cost.hpp"
#include "fab/score/constraint/min_batch_size_cost.hpp"
#include "fab/score/constraint/min_queue_time_cost.hpp"
#include "fab/score/constraint/missing_setup_time_cost.hpp"
#include "fab/score/constraint/missing_transport_time_cost.hpp"
#include "fab/score/constraint/pinned_assignments_cost.hpp"
#include "fab/score/constraint/weighted_tardiness_cost.hpp"

namespace fab {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("weightedTardinessCost", 4)
//         .soft("maxQueueTimeCost")
//         .drop("makespanCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<MachineEligibilityCost>();
    assembly.emplace<LotRoutePrecedenceCost>();
    assembly.emplace<MachineCapacityCost>();
    assembly.emplace<BatchCapacityCost>();
    assembly.emplace<BatchFamilyConflictCost>();
    assembly.emplace<MissingSetupTimeCost>();
    assembly.emplace<MachineUnavailabilityCost>();
    assembly.emplace<MaxQueueTimeCost>();
    assembly.emplace<MinQueueTimeCost>();
    assembly.emplace<MissingTransportTimeCost>();
    assembly.emplace<AuxiliaryResourceCapacityCost>();
    assembly.emplace<AuxiliaryResourceUnavailabilityCost>();
    assembly.emplace<PinnedAssignmentsCost>();
    assembly.emplace<MaxCycleTimeCost>();
    assembly.emplace<MachinePreferenceCost>();
    assembly.emplace<MinBatchSizeCost>();
    assembly.emplace<MachineLoadImbalanceCost>();
    assembly.emplace<WeightedTardinessCost>();
    assembly.emplace<CycleTimeCost>();
    assembly.emplace<MakespanCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace fab

#endif  // FAB_CONSTRAINTS_HPP
