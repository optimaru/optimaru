"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `es.solve(schedule)` scores the eight default constraints at weight 1. With a list,
only the listed constraints are scored::

    import optimaru.employee_scheduling as es
    from optimaru.employee_scheduling.constraints import (
        DayPatternCost, MaxConsecutiveDaysCost, UndesiredDayCost, get_constraints,
    )

    es.solve(schedule, constraints=[
        *get_constraints(),
        MaxConsecutiveDaysCost(value=5, worker_indices=(0, 1)),    # for two employees
        DayPatternCost(pattern="Location A,OFF,Location B"),
        DayPatternCost(pattern="WORK,WORK,WORK,WORK,WORK,WORK,WORK"),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`es.constraint_info()` reports the defaults. The levels are hard and soft: ``level="medium"`` raises ValueError.
A unit is an employee; a global constraint has one total. The other fields are the constraint's own parameters,
checked here. ``worker_indices`` / ``shift_indices`` limit a constraint to some employees or shifts (None =
all), and ``clip=False`` then charges only those.

The same constraint may be picked several times, each with its own parameters and knobs, and the picks add up.
The undesired minutes, plus the square of those beyond 2 hours::

    es.solve(schedule, constraints=[
        *get_constraints(),
        UndesiredDayCost(weight=0.01, exponent=2, offset=120),
    ])

`optimaru.employee_scheduling.models` generates its JSON constraint models from these classes. This module does
not need pydantic.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._enterprise_constraint import EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, instance_keys, score_costs
from ._constraints._common import _EsConstraint as _EsConstraint
from ._constraints._common import _Scoped as _Scoped
from ._core import CONSTRAINT_NAMES
from ._core import MAX_DAY as MAX_DAY

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.required_skill_cost import RequiredSkillCost
from ._constraints.employee_unavailability_cost import EmployeeUnavailabilityCost
from ._constraints.shift_overlap_cost import ShiftOverlapCost
from ._constraints.max_one_shift_per_day_cost import MaxOneShiftPerDayCost
from ._constraints.min_rest_cost import MinRestCost
from ._constraints.undesired_day_cost import UndesiredDayCost
from ._constraints.desired_day_cost import DesiredDayCost
from ._constraints.desired_shift_cost import DesiredShiftCost
from ._constraints.shift_count_imbalance_cost import ShiftCountImbalanceCost
from ._constraints.max_consecutive_days_cost import MaxConsecutiveDaysCost
from ._constraints.min_consecutive_days_cost import MinConsecutiveDaysCost
from ._constraints.max_consecutive_days_off_cost import MaxConsecutiveDaysOffCost
from ._constraints.rest_after_consecutive_work_cost import RestAfterConsecutiveWorkCost
from ._constraints.max_weekly_minutes_cost import MaxWeeklyMinutesCost
from ._constraints.min_weekly_minutes_cost import MinWeeklyMinutesCost
from ._constraints.min_weekly_rest_days_cost import MinWeeklyRestDaysCost
from ._constraints.assignment_cost import AssignmentCost
from ._constraints.unassigned_shifts_cost import UnassignedShiftsCost
from ._constraints.shift_count_gap_cost import ShiftCountGapCost
from ._constraints.weekly_minutes_gap_cost import WeeklyMinutesGapCost
from ._constraints.shift_coverage_cost import ShiftCoverageCost
from ._constraints.location_run_length_cost import LocationRunLengthCost
from ._constraints.rest_after_location_run_cost import RestAfterLocationRunCost
from ._constraints.location_run_gap_cost import LocationRunGapCost
from ._constraints.worker_location_count_cost import WorkerLocationCountCost
from ._constraints.day_pattern_cost import DayPatternCost
from ._constraints.target_days_off_cost import TargetDaysOffCost
from ._constraints.worker_day_count_in_range_cost import WorkerDayCountInRangeCost
from ._constraints.location_imbalance_cost import LocationImbalanceCost
from ._constraints.worker_pairing_cost import WorkerPairingCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.weekend_share_imbalance_cost import WeekendShareImbalanceCost
from ._constraints.split_weekend_cost import SplitWeekendCost
from ._constraints.backward_rotation_cost import BackwardRotationCost
from ._constraints.max_consecutive_nights_cost import MaxConsecutiveNightsCost
from ._constraints.night_share_imbalance_cost import NightShareImbalanceCost
from ._constraints.min_senior_per_day_cost import MinSeniorPerDayCost
from ._constraints.shift_start_variation_cost import ShiftStartVariationCost
from ._constraints.max_total_minutes_cost import MaxTotalMinutesCost
from ._constraints.max_working_weekends_cost import MaxWorkingWeekendsCost
from ._constraints.max_consecutive_weekends_cost import MaxConsecutiveWeekendsCost
from ._constraints.identical_weekend_shift_cost import IdenticalWeekendShiftCost
from ._constraints.rolling_window_cost import RollingWindowCost
from ._constraints.min_consecutive_days_off_cost import MinConsecutiveDaysOffCost
from ._constraints.weekly_continuous_rest_cost import WeeklyContinuousRestCost
from ._constraints.min_total_minutes_cost import MinTotalMinutesCost
from ._constraints.undesired_shift_cost import UndesiredShiftCost
from ._constraints.shift_near_day_off_cost import ShiftNearDayOffCost
from ._constraints.max_distinct_locations_cost import MaxDistinctLocationsCost
from ._constraints.site_change_rest_cost import SiteChangeRestCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "ENTERPRISE_SPEC_CLASSES",
    "SPEC_CLASSES",
    "AssignmentCost",
    "BackwardRotationCost",
    "Constraint",
    "DayPatternCost",
    "DesiredDayCost",
    "DesiredShiftCost",
    "DisruptionCost",
    "EmployeeUnavailabilityCost",
    "IdenticalWeekendShiftCost",
    "Level",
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
    "Score",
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
    "enterprise_constraints",
    "get_constraints",
    "identical_weekend_shift_cost",
    "instance_keys",
    "list_constraints",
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
    "score",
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


#: Every spec, in the order of ``CONSTRAINT_NAMES``.
SPEC_CLASSES: tuple[type[Constraint], ...] = (
    RequiredSkillCost,
    EmployeeUnavailabilityCost,
    ShiftOverlapCost,
    MaxOneShiftPerDayCost,
    MinRestCost,
    UndesiredDayCost,
    DesiredDayCost,
    DesiredShiftCost,
    ShiftCountImbalanceCost,
    MaxConsecutiveDaysCost,
    MinConsecutiveDaysCost,
    MaxConsecutiveDaysOffCost,
    RestAfterConsecutiveWorkCost,
    MaxWeeklyMinutesCost,
    MinWeeklyMinutesCost,
    MinWeeklyRestDaysCost,
    AssignmentCost,
    UnassignedShiftsCost,
    ShiftCountGapCost,
    WeeklyMinutesGapCost,
    ShiftCoverageCost,
    LocationRunLengthCost,
    RestAfterLocationRunCost,
    LocationRunGapCost,
    WorkerLocationCountCost,
    DayPatternCost,
    TargetDaysOffCost,
    WorkerDayCountInRangeCost,
    LocationImbalanceCost,
    WorkerPairingCost,
)

#: Ready-made default instances (``required_skill_cost`` is ``RequiredSkillCost()``).
required_skill_cost = RequiredSkillCost()
employee_unavailability_cost = EmployeeUnavailabilityCost()
shift_overlap_cost = ShiftOverlapCost()
max_one_shift_per_day_cost = MaxOneShiftPerDayCost()
min_rest_cost = MinRestCost()
undesired_day_cost = UndesiredDayCost()
desired_day_cost = DesiredDayCost()
desired_shift_cost = DesiredShiftCost()
shift_count_imbalance_cost = ShiftCountImbalanceCost()
max_consecutive_days_cost = MaxConsecutiveDaysCost()
min_consecutive_days_cost = MinConsecutiveDaysCost()
max_consecutive_days_off_cost = MaxConsecutiveDaysOffCost()
rest_after_consecutive_work_cost = RestAfterConsecutiveWorkCost()
max_weekly_minutes_cost = MaxWeeklyMinutesCost()
min_weekly_minutes_cost = MinWeeklyMinutesCost()
min_weekly_rest_days_cost = MinWeeklyRestDaysCost()
assignment_cost = AssignmentCost()
unassigned_shifts_cost = UnassignedShiftsCost()
shift_count_gap_cost = ShiftCountGapCost()
weekly_minutes_gap_cost = WeeklyMinutesGapCost()
shift_coverage_cost = ShiftCoverageCost()
location_run_length_cost = LocationRunLengthCost()
rest_after_location_run_cost = RestAfterLocationRunCost()
location_run_gap_cost = LocationRunGapCost()
worker_location_count_cost = WorkerLocationCountCost()
day_pattern_cost = DayPatternCost()
target_days_off_cost = TargetDaysOffCost()
worker_day_count_in_range_cost = WorkerDayCountInRangeCost()
location_imbalance_cost = LocationImbalanceCost()
worker_pairing_cost = WorkerPairingCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

#: The default set, in the order of ``es::defaultConstraints()``.
_DEFAULTS: tuple[Constraint, ...] = (
    required_skill_cost,
    employee_unavailability_cost,
    shift_overlap_cost,
    max_one_shift_per_day_cost,
    min_rest_cost,
    undesired_day_cost,
    desired_day_cost,
    shift_count_imbalance_cost,
)


# The Enterprise edition's constraints, solved on the optimaru API. This engine checks their parameters and
# raises optimaru.EnterpriseOnlyError when asked to score one.


#: Every Enterprise spec (see `enterprise_constraints()`): checked here and sent to the API, not scored here.
ENTERPRISE_SPEC_CLASSES: tuple[type[EnterpriseConstraint], ...] = (
    WeekendShareImbalanceCost,
    SplitWeekendCost,
    BackwardRotationCost,
    MaxConsecutiveNightsCost,
    NightShareImbalanceCost,
    MinSeniorPerDayCost,
    ShiftStartVariationCost,
    MaxTotalMinutesCost,
    MaxWorkingWeekendsCost,
    MaxConsecutiveWeekendsCost,
    IdenticalWeekendShiftCost,
    RollingWindowCost,
    MinConsecutiveDaysOffCost,
    WeeklyContinuousRestCost,
    MinTotalMinutesCost,
    UndesiredShiftCost,
    ShiftNearDayOffCost,
    MaxDistinctLocationsCost,
    SiteChangeRestCost,
)

weekend_share_imbalance_cost = WeekendShareImbalanceCost()
split_weekend_cost = SplitWeekendCost()
backward_rotation_cost = BackwardRotationCost()
max_consecutive_nights_cost = MaxConsecutiveNightsCost()
night_share_imbalance_cost = NightShareImbalanceCost()
min_senior_per_day_cost = MinSeniorPerDayCost()
shift_start_variation_cost = ShiftStartVariationCost()
max_total_minutes_cost = MaxTotalMinutesCost()
max_working_weekends_cost = MaxWorkingWeekendsCost()
max_consecutive_weekends_cost = MaxConsecutiveWeekendsCost()
identical_weekend_shift_cost = IdenticalWeekendShiftCost()
rolling_window_cost = RollingWindowCost()
min_consecutive_days_off_cost = MinConsecutiveDaysOffCost()
weekly_continuous_rest_cost = WeeklyContinuousRestCost()
min_total_minutes_cost = MinTotalMinutesCost()
undesired_shift_cost = UndesiredShiftCost()
shift_near_day_off_cost = ShiftNearDayOffCost()
max_distinct_locations_cost = MaxDistinctLocationsCost()
site_change_rest_cost = SiteChangeRestCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case, one ready-made instance each.

    An Enterprise account solves them on the optimaru API; this engine raises `optimaru.EnterpriseOnlyError` for
    them.
    """
    return _enterprise_constraints(globals())


def list_constraints() -> list[str]:
    """Every constraint name `DecomposedCalculator.add` accepts. `constraint_info()` has their defaults, and one
    more row for ``disruption_cost``, which needs a reference plan.
    """
    return list(CONSTRAINT_NAMES)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the eight default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([RequiredSkillCost(), UndesiredDayCost(weight=2.0)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what ``constraint_costs(schedule, constraints)`` returns for the same list (None = the defaults
    in both). Fetch it once and rescore it with other weights, levels, exponents or offsets. The result equals
    the engine's. A second pick of a constraint without parameters may be scored from costs that hold it once;
    one with parameters needs its own ``"<name>#<k>"`` entry.
    """
    return score_costs(costs, get_constraints(constraints))
