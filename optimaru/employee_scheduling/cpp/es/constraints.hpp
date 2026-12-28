#ifndef ES_CONSTRAINTS_HPP
#define ES_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here, a line in
// catalogConstraints() (and in defaultConstraints() for the default set) and an entry in the
// factory of bindings.cpp.

#include "es/score/constraint/common.hpp"
#include "es/score/constraint/assignment_constraint.hpp"
#include "es/score/constraint/assignment_cost.hpp"
#include "es/score/constraint/assignment_delta_group.hpp"
#include "es/score/constraint/date_overlap_constraint.hpp"
#include "es/score/constraint/day_pattern_cost.hpp"
#include "es/score/constraint/day_presence_constraint.hpp"
#include "es/score/constraint/desired_day_cost.hpp"
#include "es/score/constraint/desired_shift_cost.hpp"
#include "es/score/constraint/employee_unavailability_cost.hpp"
#include "es/score/constraint/location_imbalance_cost.hpp"
#include "es/score/constraint/location_presence_base.hpp"
#include "es/score/constraint/location_run_gap_cost.hpp"
#include "es/score/constraint/location_run_length_cost.hpp"
#include "es/score/constraint/max_consecutive_days_cost.hpp"
#include "es/score/constraint/max_consecutive_days_off_cost.hpp"
#include "es/score/constraint/max_one_shift_per_day_cost.hpp"
#include "es/score/constraint/max_weekly_minutes_cost.hpp"
#include "es/score/constraint/min_consecutive_days_cost.hpp"
#include "es/score/constraint/min_rest_cost.hpp"
#include "es/score/constraint/min_weekly_minutes_cost.hpp"
#include "es/score/constraint/min_weekly_rest_days_cost.hpp"
#include "es/score/constraint/required_skill_cost.hpp"
#include "es/score/constraint/rest_after_consecutive_work_cost.hpp"
#include "es/score/constraint/rest_after_location_run_cost.hpp"
#include "es/score/constraint/scoped_unit.hpp"
#include "es/score/constraint/shift_count_gap_cost.hpp"
#include "es/score/constraint/shift_count_imbalance_cost.hpp"
#include "es/score/constraint/shift_coverage_cost.hpp"
#include "es/score/constraint/shift_overlap_cost.hpp"
#include "es/score/constraint/target_days_off_cost.hpp"
#include "es/score/constraint/unassigned_shifts_cost.hpp"
#include "es/score/constraint/undesired_day_cost.hpp"
#include "es/score/constraint/weekly_minutes_constraint.hpp"
#include "es/score/constraint/weekly_minutes_gap_cost.hpp"
#include "es/score/constraint/worker_day_count_in_range_cost.hpp"
#include "es/score/constraint/worker_location_count_cost.hpp"
#include "es/score/constraint/worker_pairing_cost.hpp"

namespace es {

// The eight default constraints, each with its own defaults: the same score as the full recompute,
// ScoreCalculator::score. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints().weight("undesiredDayCost", 5).soft("minRestCost").into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<RequiredSkillCost>();
    assembly.emplace<EmployeeUnavailabilityCost>();
    assembly.emplace<ShiftOverlapCost>();
    assembly.emplace<MaxOneShiftPerDayCost>();
    assembly.emplace<MinRestCost>();
    assembly.emplace<UndesiredDayCost>();
    assembly.emplace<DesiredDayCost>();
    assembly.emplace<ShiftCountImbalanceCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calc) { defaultConstraints().into(calc); }

// Every component the factory in bindings.cpp can build, once each, at its defaults and in the
// order of CONSTRAINT_NAMES. constraint_info() reads the catalog off this: the eight defaults, then
// the 22 others. catalog_info checks that both assemblies declare the defaults alike.
inline ConstraintAssembly catalogConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<RequiredSkillCost>();
    assembly.emplace<EmployeeUnavailabilityCost>();
    assembly.emplace<ShiftOverlapCost>();
    assembly.emplace<MaxOneShiftPerDayCost>();
    assembly.emplace<MinRestCost>();
    assembly.emplace<UndesiredDayCost>();
    assembly.emplace<DesiredDayCost>();
    assembly.emplace<DesiredShiftCost>();
    assembly.emplace<ShiftCountImbalanceCost>();
    assembly.emplace<MaxConsecutiveDaysCost>();
    assembly.emplace<MinConsecutiveDaysCost>();
    assembly.emplace<MaxConsecutiveDaysOffCost>();
    assembly.emplace<RestAfterConsecutiveWorkCost>();
    assembly.emplace<MaxWeeklyMinutesCost>();
    assembly.emplace<MinWeeklyMinutesCost>();
    assembly.emplace<MinWeeklyRestDaysCost>();
    assembly.emplace<AssignmentCost>();
    assembly.emplace<UnassignedShiftsCost>();
    assembly.emplace<ShiftCountGapCost>();
    assembly.emplace<WeeklyMinutesGapCost>();
    assembly.emplace<ShiftCoverageCost>();
    assembly.emplace<LocationRunLengthCost>();
    assembly.emplace<RestAfterLocationRunCost>();
    assembly.emplace<LocationRunGapCost>();
    assembly.emplace<WorkerLocationCountCost>();
    assembly.emplace<DayPatternCost>();
    assembly.emplace<TargetDaysOffCost>();
    assembly.emplace<WorkerDayCountInRangeCost>();
    assembly.emplace<LocationImbalanceCost>();
    assembly.emplace<WorkerPairingCost>();
    return assembly;
}

}  // namespace es

#endif  // ES_CONSTRAINTS_HPP
