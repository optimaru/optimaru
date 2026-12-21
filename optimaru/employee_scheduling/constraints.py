"""Constraint specs — one class per constraint of the employee-scheduling engine.

Each spec names one C++ component (``name`` is its Python registry name, the
C++ name in snake_case) and carries the five knobs every optimaru constraint
takes, plus the constraint's own domain parameters::

    constraints = [
        RequiredSkillCost(),                         # hard, default weight
        MinRestCost(weight=0.25, level="soft"),      # demoted to a cheap soft cost
        UndesiredDayCost(weight=2.0, per_day=True),  # soft, double weight, 1 per day
        ShiftCountImbalanceCost(exponent=2.0),
        MaxConsecutiveDaysCost(value=5, worker_indices=(0, 1)),   # scoped
        DayPatternCost(pattern="Location A,OFF,Location B"),
        DayPatternCost(pattern="WORK,WORK,WORK,WORK,WORK,WORK,WORK"),  # same constraint, again
        UndesiredDayCost(weight=0.01, exponent=2, offset=120),   # + (minutes beyond 2 h)^2
    ]
    solver.solve(schedule, DecomposedCalculator(get_constraints(constraints)))

The knobs (see ``_constraint.py``):

- ``weight``   ``None`` = the component's default weight (C++ kDefaultWeight;
               1 for every employee-scheduling constraint); otherwise a
               finite number >= 0.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping, > 0: per employee for a unit
               constraint, on the single total for a global one.
- ``offset``   (keyword) a shift of that shaping, any finite number (0.0 =
               none), at the same granularity.
- ``clip``     (keyword) ``True`` (the default, the threshold) counts only
               what lies beyond the offset, ``sign(c) * max(0, |c| - offset)
               ** exponent``; ``False`` (the literal formula) shapes ``c -
               offset`` as it is, which charges every employee the constraint
               evaluates (a raw 0 included; a worker-scoped constraint evaluates
               only the employees in its scope) and rewards a cost below the
               offset. With an offset it is refused on hard (the pick's level,
               or the default: ``RequiredSkillCost`` and the other hard constraints),
               because hard 0 must mean no violation.

The defaults live in C++ only; ``optimaru.employee_scheduling.constraint_info()`` reports
them for all 30 constraints. Every other field is a domain parameter
(``spec.params()``), including the constraint scope ``worker_indices`` /
``shift_indices`` (engine indices; ``None`` = everyone) of the unit
constraints and of ``ShiftCoverageCost``. A domain parameter's bounds are
declared once, in the class's ``bounds``, and checked here; the JSON constraint
models (``optimaru.employee_scheduling.models``) are generated from these classes and turn
the same bounds into pydantic constraints.

One constraint may be picked several times, with different parameters, scope
or knobs, its level included (``x**2 + x**3`` is two picks, ``exponent=2``
and ``exponent=3``) or with the same ones (identical picks count
twice); the C++ factory scores each instance on its own,
``constraint_totals()`` tells them apart by label and ``constraint_costs()``
keys the k-th instance ``"<name>#<k>"``.
(The module also carries ready-made default instances: ``required_skill_cost``
is ``RequiredSkillCost()``, and so on.)

This module does not need pydantic.
"""

from .._constraint import (
    Constraint,
    EnterpriseConstraint,
    Level,
    Score,
    adopt_spec_classes,
    instance_keys,
    score_costs,
    select,
)
from .._constraint import Disruption as Disruption
from .._constraint import enterprise_constraints as _enterprise_constraints
from ._constraints._common import _EsConstraint as _EsConstraint
from ._constraints._common import _Scoped as _Scoped
from ._core import MAX_DAY as MAX_DAY

# The spec classes, one per file, in definition order: the order of the reference docs.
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


#: Every spec, in the C++ factory order (= ``CONSTRAINT_NAMES``).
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

#: Ready-made default instances at the default weights and parameters, one per
#: constraint (``required_skill_cost`` is ``RequiredSkillCost()``).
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

#: The default set, in the order ``es::defaultConstraints()`` builds it (the
#: first rows of ``constraint_info()``). The other 22 are opt-in constraints.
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


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


#: Every Enterprise spec (see `enterprise_constraints()`): declared, checked and sent to the API, not scored here.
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
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function, as a list of specs. No argument = the eight defaults.

    The same entry point every use case in this repo exposes, so "start from
    the defaults and change one thing" reads the same everywhere::

        from optimaru.employee_scheduling.constraints import UndesiredDayCost, get_constraints

        solver.solve(schedule, DecomposedCalculator(get_constraints()))
        solver.solve(schedule, DecomposedCalculator(get_constraints([
            RequiredSkillCost(), UndesiredDayCost(weight=2.0),
        ])))

    Passing `constraints` uses that list as given — only what is in it is
    scored. An empty list is an error, not "the defaults". A constraint may
    appear several times, with different parameters (scope included) or
    knobs, or with the same ones: every pick is its own instance, scored on
    its own, and the instances add up.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs with a selection — pure Python, the engine's arithmetic.

    `costs` must be ``constraint_costs(schedule, constraints)`` of the SAME
    list (repeated constraints are keyed ``"<name>#<k>"``); None = the defaults on
    both sides. Each spec's weight / level / exponent / offset / clip re-prices
    its entry without another scoring pass. A repeat of a constraint without domain
    parameters may also be scored from costs that hold it once (the same raw
    costs); a parametrized repeat needs its own ``"<name>#<k>"`` entry.
    """
    return score_costs(costs, get_constraints(constraints))
