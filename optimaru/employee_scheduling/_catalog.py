"""Every constraint of `optimaru.employee_scheduling`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.assignment_cost import AssignmentCost
from ._constraints.backward_rotation_cost import BackwardRotationCost
from ._constraints.day_pattern_cost import DayPatternCost
from ._constraints.desired_day_cost import DesiredDayCost
from ._constraints.desired_shift_cost import DesiredShiftCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.employee_unavailability_cost import EmployeeUnavailabilityCost
from ._constraints.identical_weekend_shift_cost import IdenticalWeekendShiftCost
from ._constraints.location_imbalance_cost import LocationImbalanceCost
from ._constraints.location_run_gap_cost import LocationRunGapCost
from ._constraints.location_run_length_cost import LocationRunLengthCost
from ._constraints.max_consecutive_days_cost import MaxConsecutiveDaysCost
from ._constraints.max_consecutive_days_off_cost import MaxConsecutiveDaysOffCost
from ._constraints.max_consecutive_nights_cost import MaxConsecutiveNightsCost
from ._constraints.max_consecutive_weekends_cost import MaxConsecutiveWeekendsCost
from ._constraints.max_distinct_locations_cost import MaxDistinctLocationsCost
from ._constraints.max_one_shift_per_day_cost import MaxOneShiftPerDayCost
from ._constraints.max_total_minutes_cost import MaxTotalMinutesCost
from ._constraints.max_weekly_minutes_cost import MaxWeeklyMinutesCost
from ._constraints.max_working_weekends_cost import MaxWorkingWeekendsCost
from ._constraints.min_consecutive_days_cost import MinConsecutiveDaysCost
from ._constraints.min_consecutive_days_off_cost import MinConsecutiveDaysOffCost
from ._constraints.min_rest_cost import MinRestCost
from ._constraints.min_senior_per_day_cost import MinSeniorPerDayCost
from ._constraints.min_total_minutes_cost import MinTotalMinutesCost
from ._constraints.min_weekly_minutes_cost import MinWeeklyMinutesCost
from ._constraints.min_weekly_rest_days_cost import MinWeeklyRestDaysCost
from ._constraints.night_share_imbalance_cost import NightShareImbalanceCost
from ._constraints.required_skill_cost import RequiredSkillCost
from ._constraints.rest_after_consecutive_work_cost import RestAfterConsecutiveWorkCost
from ._constraints.rest_after_location_run_cost import RestAfterLocationRunCost
from ._constraints.rolling_window_cost import RollingWindowCost
from ._constraints.shift_count_gap_cost import ShiftCountGapCost
from ._constraints.shift_count_imbalance_cost import ShiftCountImbalanceCost
from ._constraints.shift_coverage_cost import ShiftCoverageCost
from ._constraints.shift_near_day_off_cost import ShiftNearDayOffCost
from ._constraints.shift_overlap_cost import ShiftOverlapCost
from ._constraints.shift_start_variation_cost import ShiftStartVariationCost
from ._constraints.site_change_rest_cost import SiteChangeRestCost
from ._constraints.split_weekend_cost import SplitWeekendCost
from ._constraints.target_days_off_cost import TargetDaysOffCost
from ._constraints.unassigned_shifts_cost import UnassignedShiftsCost
from ._constraints.undesired_day_cost import UndesiredDayCost
from ._constraints.undesired_shift_cost import UndesiredShiftCost
from ._constraints.weekend_share_imbalance_cost import WeekendShareImbalanceCost
from ._constraints.weekly_continuous_rest_cost import WeeklyContinuousRestCost
from ._constraints.weekly_minutes_gap_cost import WeeklyMinutesGapCost
from ._constraints.worker_day_count_in_range_cost import WorkerDayCountInRangeCost
from ._constraints.worker_location_count_cost import WorkerLocationCountCost
from ._constraints.worker_pairing_cost import WorkerPairingCost

__all__ = [
    "AssignmentCost",
    "BackwardRotationCost",
    "DayPatternCost",
    "DesiredDayCost",
    "DesiredShiftCost",
    "DisruptionCost",
    "EmployeeUnavailabilityCost",
    "IdenticalWeekendShiftCost",
    "LocationImbalanceCost",
    "LocationRunGapCost",
    "LocationRunLengthCost",
    "MaxConsecutiveDaysCost",
    "MaxConsecutiveDaysOffCost",
    "MaxConsecutiveNightsCost",
    "MaxConsecutiveWeekendsCost",
    "MaxDistinctLocationsCost",
    "MaxOneShiftPerDayCost",
    "MaxTotalMinutesCost",
    "MaxWeeklyMinutesCost",
    "MaxWorkingWeekendsCost",
    "MinConsecutiveDaysCost",
    "MinConsecutiveDaysOffCost",
    "MinRestCost",
    "MinSeniorPerDayCost",
    "MinTotalMinutesCost",
    "MinWeeklyMinutesCost",
    "MinWeeklyRestDaysCost",
    "NightShareImbalanceCost",
    "RequiredSkillCost",
    "RestAfterConsecutiveWorkCost",
    "RestAfterLocationRunCost",
    "RollingWindowCost",
    "ShiftCountGapCost",
    "ShiftCountImbalanceCost",
    "ShiftCoverageCost",
    "ShiftNearDayOffCost",
    "ShiftOverlapCost",
    "ShiftStartVariationCost",
    "SiteChangeRestCost",
    "SplitWeekendCost",
    "TargetDaysOffCost",
    "UnassignedShiftsCost",
    "UndesiredDayCost",
    "UndesiredShiftCost",
    "WeekendShareImbalanceCost",
    "WeeklyContinuousRestCost",
    "WeeklyMinutesGapCost",
    "WorkerDayCountInRangeCost",
    "WorkerLocationCountCost",
    "WorkerPairingCost",
    "assignment_cost",
    "backward_rotation_cost",
    "day_pattern_cost",
    "desired_day_cost",
    "desired_shift_cost",
    "disruption_cost",
    "employee_unavailability_cost",
    "identical_weekend_shift_cost",
    "location_imbalance_cost",
    "location_run_gap_cost",
    "location_run_length_cost",
    "max_consecutive_days_cost",
    "max_consecutive_days_off_cost",
    "max_consecutive_nights_cost",
    "max_consecutive_weekends_cost",
    "max_distinct_locations_cost",
    "max_one_shift_per_day_cost",
    "max_total_minutes_cost",
    "max_weekly_minutes_cost",
    "max_working_weekends_cost",
    "min_consecutive_days_cost",
    "min_consecutive_days_off_cost",
    "min_rest_cost",
    "min_senior_per_day_cost",
    "min_total_minutes_cost",
    "min_weekly_minutes_cost",
    "min_weekly_rest_days_cost",
    "night_share_imbalance_cost",
    "required_skill_cost",
    "rest_after_consecutive_work_cost",
    "rest_after_location_run_cost",
    "rolling_window_cost",
    "shift_count_gap_cost",
    "shift_count_imbalance_cost",
    "shift_coverage_cost",
    "shift_near_day_off_cost",
    "shift_overlap_cost",
    "shift_start_variation_cost",
    "site_change_rest_cost",
    "split_weekend_cost",
    "target_days_off_cost",
    "unassigned_shifts_cost",
    "undesired_day_cost",
    "undesired_shift_cost",
    "weekend_share_imbalance_cost",
    "weekly_continuous_rest_cost",
    "weekly_minutes_gap_cost",
    "worker_day_count_in_range_cost",
    "worker_location_count_cost",
    "worker_pairing_cost",
]

assignment_cost = AssignmentCost()
backward_rotation_cost = BackwardRotationCost()
day_pattern_cost = DayPatternCost()
desired_day_cost = DesiredDayCost()
desired_shift_cost = DesiredShiftCost()
disruption_cost = DisruptionCost()
employee_unavailability_cost = EmployeeUnavailabilityCost()
identical_weekend_shift_cost = IdenticalWeekendShiftCost()
location_imbalance_cost = LocationImbalanceCost()
location_run_gap_cost = LocationRunGapCost()
location_run_length_cost = LocationRunLengthCost()
max_consecutive_days_cost = MaxConsecutiveDaysCost()
max_consecutive_days_off_cost = MaxConsecutiveDaysOffCost()
max_consecutive_nights_cost = MaxConsecutiveNightsCost()
max_consecutive_weekends_cost = MaxConsecutiveWeekendsCost()
max_distinct_locations_cost = MaxDistinctLocationsCost()
max_one_shift_per_day_cost = MaxOneShiftPerDayCost()
max_total_minutes_cost = MaxTotalMinutesCost()
max_weekly_minutes_cost = MaxWeeklyMinutesCost()
max_working_weekends_cost = MaxWorkingWeekendsCost()
min_consecutive_days_cost = MinConsecutiveDaysCost()
min_consecutive_days_off_cost = MinConsecutiveDaysOffCost()
min_rest_cost = MinRestCost()
min_senior_per_day_cost = MinSeniorPerDayCost()
min_total_minutes_cost = MinTotalMinutesCost()
min_weekly_minutes_cost = MinWeeklyMinutesCost()
min_weekly_rest_days_cost = MinWeeklyRestDaysCost()
night_share_imbalance_cost = NightShareImbalanceCost()
required_skill_cost = RequiredSkillCost()
rest_after_consecutive_work_cost = RestAfterConsecutiveWorkCost()
rest_after_location_run_cost = RestAfterLocationRunCost()
rolling_window_cost = RollingWindowCost()
shift_count_gap_cost = ShiftCountGapCost()
shift_count_imbalance_cost = ShiftCountImbalanceCost()
shift_coverage_cost = ShiftCoverageCost()
shift_near_day_off_cost = ShiftNearDayOffCost()
shift_overlap_cost = ShiftOverlapCost()
shift_start_variation_cost = ShiftStartVariationCost()
site_change_rest_cost = SiteChangeRestCost()
split_weekend_cost = SplitWeekendCost()
target_days_off_cost = TargetDaysOffCost()
unassigned_shifts_cost = UnassignedShiftsCost()
undesired_day_cost = UndesiredDayCost()
undesired_shift_cost = UndesiredShiftCost()
weekend_share_imbalance_cost = WeekendShareImbalanceCost()
weekly_continuous_rest_cost = WeeklyContinuousRestCost()
weekly_minutes_gap_cost = WeeklyMinutesGapCost()
worker_day_count_in_range_cost = WorkerDayCountInRangeCost()
worker_location_count_cost = WorkerLocationCountCost()
worker_pairing_cost = WorkerPairingCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
