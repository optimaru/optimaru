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

import operator
from dataclasses import dataclass, field
from typing import ClassVar, Literal

from .._constraint import Constraint, Disruption, EnterpriseConstraint, Level, Score, instance_keys, score_costs, select
from .._constraint import enterprise_constraints as _enterprise_constraints
from ._core import MAX_DAY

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

_CHECKS = {
    "ge": (operator.ge, ">="),
    "gt": (operator.gt, ">"),
    "le": (operator.le, "<="),
    "lt": (operator.lt, "<"),
}


@dataclass(frozen=True)
class _EsConstraint(Constraint, abstract=True):
    """ES specs: the shared knobs plus domain parameters with declared bounds."""

    # {field: {"ge": 1}}: declared ONCE; enforced here and turned into pydantic
    # bounds (and JSON-schema minimum/maximum) by models.py.
    bounds: ClassVar[dict[str, dict[str, float]]] = {}

    def __post_init__(self):
        super().__post_init__()
        for field_name, limits in type(self).bounds.items():
            value = getattr(self, field_name)
            for op, limit in limits.items():
                check, symbol = _CHECKS[op]
                if value is not None and not check(value, limit):
                    raise ValueError(f"constraint {self.name!r}: {field_name} must be {symbol} {limit}, not {value!r}")


@dataclass(frozen=True)
class _Scoped(_EsConstraint, abstract=True):
    """A unit constraint that may be restricted to workers / shifts.

    ``worker_indices`` / ``shift_indices`` are engine indices (positions in the
    schedule's employee / shift lists); ``None`` = no restriction on that
    dimension, an empty tuple = nobody / no shift. A worker scope skips the
    other employees entirely; a shift scope counts only the listed shifts.
    """

    worker_indices: tuple[int, ...] | None = None
    shift_indices: tuple[int, ...] | None = None


# ---------------------------------------------------------------------------
# The eight defaults
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class RequiredSkillCost(_Scoped):
    """1 per assigned shift whose required skill the employee lacks. Default: hard, weight 1."""

    name = "required_skill_cost"
    label_en = "Required skill"
    label_ko = "필수 기술"
    description_en = (
        "Assigned shifts whose required skill the employee lacks (pinned shifts are not judged again). "
        "One unit of cost is one such shift; 0 means every shift is staffed by someone with its skill."
    )
    description_ko = (
        "배정된 근무 가운데 맡은 직원에게 그 근무의 필수 기술이 없는 근무를 셉니다(고정 근무는 다시 따지지 않습니다). "
        "해당 근무마다 비용 1을 더하며, 0이면 모든 근무를 그 기술을 가진 사람이 맡습니다."
    )


@dataclass(frozen=True)
class EmployeeUnavailabilityCost(_Scoped):
    """Minutes of assigned shifts on the employee's unavailable days. Default: hard, weight 1."""

    name = "employee_unavailability_cost"
    label_en = "Employee unavailability"
    label_ko = "근무 불가일"
    description_en = (
        "Minutes of assigned shifts that fall on a day the employee is unavailable (pinned shifts are not counted). "
        "One unit of cost is one minute; 0 means nobody works on a day they are unavailable."
    )
    description_ko = (
        "직원이 근무할 수 없는 날에 걸친 배정 근무 시간을 분 단위로 더합니다(고정 근무는 세지 않습니다). "
        "1분이 비용 1이며, 0이면 아무도 근무 불가일에 일하지 않습니다."
    )


@dataclass(frozen=True)
class ShiftOverlapCost(_Scoped):
    """Overlap minutes between two shifts of the same employee. Default: hard, weight 1."""

    name = "shift_overlap_cost"
    label_en = "Shift overlap"
    label_ko = "근무 시간 겹침"
    description_en = (
        "Minutes by which two shifts of the same employee overlap, summed over all pairs. "
        "One unit of cost is one overlapping minute; 0 means no employee holds overlapping shifts."
    )
    description_ko = (
        "같은 직원의 두 근무가 겹치는 시간을 모든 쌍에 대해 분 단위로 더합니다. "
        "겹치는 1분이 비용 1이며, 0이면 겹치는 근무를 맡은 직원이 없습니다."
    )


@dataclass(frozen=True)
class MaxOneShiftPerDayCost(_Scoped):
    """1 per PAIR of same-employee shifts starting on the same day. Default: hard, weight 1."""

    name = "max_one_shift_per_day_cost"
    label_en = "One shift per day"
    label_ko = "하루 한 근무"
    description_en = (
        "Pairs of shifts of the same employee that start on the same day (three shifts on one day are three pairs). "
        "One unit of cost is one pair; 0 means everyone works at most one shift a day."
    )
    description_ko = (
        "같은 날 시작하는 같은 직원의 근무 쌍을 셉니다(하루에 세 근무면 세 쌍입니다). "
        "한 쌍이 비용 1이며, 0이면 모두 하루에 한 근무 이하로 일합니다."
    )


@dataclass(frozen=True)
class MinRestCost(_Scoped):
    """Rest shortfall below `min_gap_minutes` (default 600 = 10 hours) between two
    same-employee shifts. Default: hard, weight 1."""

    name = "min_rest_cost"
    label_en = "Minimum rest"
    label_ko = "최소 휴식"
    description_en = (
        "Rest shortfall below min_gap_minutes (default 600, ten hours) between two shifts of the same employee, "
        "summed over all pairs; a zero gap counts. "
        "One unit of cost is one minute short; 0 means every two shifts are far enough apart."
    )
    description_ko = (
        "같은 직원의 두 근무 사이 휴식이 min_gap_minutes(기본 600분, 10시간)보다 모자란 시간을 "
        "모든 쌍에 대해 분 단위로 더합니다. 간격이 0이어도 셉니다. "
        "모자란 1분이 비용 1이며, 0이면 모든 근무 사이에 충분한 휴식이 있습니다."
    )
    bounds = {"min_gap_minutes": {"ge": 0}}
    min_gap_minutes: int = 600


@dataclass(frozen=True)
class UndesiredDayCost(_Scoped):
    """Minutes on the employee's undesired days, or 1 per such shift with `per_day`.
    Default: soft, weight 1."""

    name = "undesired_day_cost"
    label_en = "Undesired day"
    label_ko = "기피일 근무"
    description_en = (
        "Minutes of assigned shifts on a day the employee asked to avoid, or with per_day one per such shift "
        "(pinned shifts are not counted). "
        "One unit of cost is one minute (one shift with per_day); 0 means nobody works on a day they wanted off."
    )
    description_ko = (
        "직원이 피하고 싶다고 한 날에 배정된 근무 시간을 분 단위로 더하고, per_day이면 그런 근무를 하나씩 셉니다"
        "(고정 근무는 세지 않습니다). "
        "1분(per_day이면 근무 하나)이 비용 1이며, 0이면 아무도 기피일에 일하지 않습니다."
    )
    per_day: bool = False


@dataclass(frozen=True)
class DesiredDayCost(_Scoped):
    """Reward: minus the minutes on the employee's desired days, or minus 1 per such
    shift with `per_day` (raw <= 0; never hard). Default: soft, weight 1."""

    name = "desired_day_cost"
    label_en = "Desired day"
    label_ko = "희망일 근무"
    description_en = (
        "A reward: minus the minutes of assigned shifts on a day the employee asked to work, "
        "or with per_day minus one per such shift (pinned shifts are not counted). "
        "The raw cost is never positive; 0 means no desired day is worked. It cannot be made hard."
    )
    description_ko = (
        "보상 항목입니다. 직원이 일하고 싶다고 한 날에 배정된 근무 시간(per_day이면 근무 수)을 음수로 셉니다"
        "(고정 근무는 세지 않습니다). "
        "원시 비용은 0 이하이며, 0이면 희망일에 배정된 근무가 없습니다. 하드 제약으로 바꿀 수 없습니다."
    )
    per_day: bool = False


@dataclass(frozen=True)
class DesiredShiftCost(_Scoped):
    """Reward: minus 1 per assigned shift whose (day, location) the employee asked for
    in ``desired_shifts`` — the location must match, not just the day (raw <= 0;
    never hard). Default: soft, weight 1."""

    name = "desired_shift_cost"
    label_en = "Desired shift"
    label_ko = "희망 근무"
    description_en = (
        "A reward: minus one per assigned shift whose day and location the employee asked for (desired_shifts); "
        "another location on that day earns nothing. "
        "The raw cost is never positive; 0 means no wish is granted. It cannot be made hard."
    )
    description_ko = (
        "보상 항목입니다. 직원이 desired_shifts로 요청한 날짜와 장소가 모두 맞는 배정 근무마다 -1을 셉니다. "
        "같은 날 다른 장소는 해당하지 않습니다. "
        "원시 비용은 0 이하입니다. 값이 0이면 반영된 요청이 없습니다. 하드 제약으로 바꿀 수 없습니다."
    )


@dataclass(frozen=True)
class ShiftCountImbalanceCost(_EsConstraint):
    """Load-balancing unfairness of the per-employee shift counts, sqrt(sum of squared
    deviations) (global). Default: soft, weight 1."""

    name = "shift_count_imbalance_cost"
    label_en = "Shift count imbalance"
    label_ko = "근무 수 불균형"
    description_en = (
        "How unevenly the shifts are spread: the square root of the summed squared deviations of each employee's "
        "shift count from the mean, rounded to six significant figures; employees without a shift count too. "
        "0 means everyone holds the same number of shifts."
    )
    description_ko = (
        "근무가 직원들에게 얼마나 고르지 않게 나뉘었는지 나타냅니다. 직원별 근무 수가 평균에서 벗어난 정도의 "
        "제곱합에 제곱근을 씌운 값(유효숫자 6자리)이며, 근무가 없는 직원도 포함합니다. "
        "0이면 모두 같은 수의 근무를 맡습니다."
    )


# ---------------------------------------------------------------------------
# Opt-in constraints (not in the default set)
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class MaxConsecutiveDaysCost(_Scoped):
    """Days beyond `value` in any run of consecutive worked days (value=6: "at most 6
    days in a row"). Default: hard, weight 1."""

    name = "max_consecutive_days_cost"
    label_en = "Max consecutive work days"
    label_ko = "최대 연속 근무일"
    description_en = (
        "Days beyond value (default 6) in each run of consecutive worked days; "
        "a day counts once even with several shifts. "
        "One unit of cost is one day too many; 0 means nobody works more than value days in a row."
    )
    description_ko = (
        "연속으로 일한 날이 value(기본 6)를 넘는 일수를 근무 묶음마다 더합니다. "
        "하루에 근무가 여럿이어도 하루로 셉니다. "
        "초과한 하루가 비용 1이며, 0이면 아무도 value일보다 길게 연속 근무하지 않습니다."
    )
    bounds = {"value": {"ge": 1}}
    value: int = 6


@dataclass(frozen=True)
class MinConsecutiveDaysCost(_Scoped):
    """Shortfall below `value` of any run of consecutive worked days ("if you work,
    work at least `value` days in a row"). Default: soft, weight 1."""

    name = "min_consecutive_days_cost"
    label_en = "Min consecutive work days"
    label_ko = "최소 연속 근무일"
    description_en = (
        "Shortfall below value (default 2) of each run of consecutive worked days; "
        "a run that reaches the last scheduled day is waived. "
        "One unit of cost is one day short; 0 means every stretch of work lasts at least value days."
    )
    description_ko = (
        "연속 근무 묶음이 value(기본 2)일보다 짧을 때 모자란 일수를 더합니다. "
        "계획 기간의 마지막 날까지 이어지는 묶음은 제외합니다. "
        "모자란 하루가 비용 1이며, 0이면 모든 연속 근무가 value일 이상입니다."
    )
    bounds = {"value": {"ge": 1}}
    value: int = 2


@dataclass(frozen=True)
class MaxConsecutiveDaysOffCost(_Scoped):
    """Interior runs of more than `value` consecutive days off (bounded by work on both
    sides; off days at the horizon edge are not counted). Default: soft, weight 1."""

    name = "max_consecutive_days_off_cost"
    label_en = "Max days off in a row"
    label_ko = "최대 연속 휴무일"
    description_en = (
        "Days beyond value (default 3) in each run of days off that lies between two worked days; "
        "off days at either end of the horizon do not count. "
        "One unit of cost is one day off too many; 0 means no gap between worked days is longer than value."
    )
    description_ko = (
        "두 근무일 사이에 낀 연속 휴무가 value(기본 3)일을 넘는 일수를 더합니다. "
        "계획 기간 양 끝의 휴무는 세지 않습니다. "
        "초과한 하루가 비용 1이며, 0이면 근무 사이 휴무가 value일보다 길지 않습니다."
    )
    bounds = {"value": {"ge": 1}}
    value: int = 3


@dataclass(frozen=True)
class RestAfterConsecutiveWorkCost(_Scoped):
    """After >= `work_days` consecutive worked days, the shortfall of the following rest
    below `rest_days` (a run at the end of the horizon is not counted). Default: hard,
    weight 1."""

    name = "rest_after_consecutive_work_cost"
    label_en = "Rest after a work stretch"
    label_ko = "연속 근무 후 휴식"
    description_en = (
        "After work_days (default 6) or more worked days in a row, the employee needs rest_days (default 3) days off "
        "before working again; a run at the end of the horizon is not counted. "
        "One unit of cost is one rest day missing; 0 means every long stretch is followed by enough rest."
    )
    description_ko = (
        "work_days(기본 6)일 이상 연속으로 일한 뒤에는 다시 일하기 전에 rest_days(기본 3)일을 쉬어야 합니다. "
        "계획 기간 끝에 걸친 묶음은 세지 않습니다. "
        "모자란 휴식일 하루가 비용 1이며, 0이면 긴 연속 근무 뒤에 늘 충분히 쉽니다."
    )
    bounds = {"work_days": {"ge": 1}, "rest_days": {"ge": 1}}
    work_days: int = 6
    rest_days: int = 3


@dataclass(frozen=True)
class MaxWeeklyMinutesCost(_Scoped):
    """Assigned minutes beyond `minutes` in any calendar week (7-day blocks from
    `week_anchor`; a shift counts fully in its start week). 2400 = a 40-hour week.
    Default: hard, weight 1."""

    name = "max_weekly_minutes_cost"
    label_en = "Max minutes per week"
    label_ko = "주간 최대 근무 시간"
    description_en = (
        "Assigned minutes beyond minutes (default 2400, a 40-hour week) in each calendar week of 7 days "
        "from week_anchor (default day 0). One unit of cost is one minute over; 0 means no week is over the limit."
    )
    description_ko = (
        "week_anchor(기본 0일)부터 7일씩 나눈 주마다 배정 시간이 minutes(기본 2400분, 주 40시간)를 넘는 분을 "
        "더합니다. 초과한 1분이 비용 1이며, 0이면 한도를 넘는 주가 없습니다."
    )
    bounds = {"minutes": {"ge": 0}}
    minutes: int = 40 * 60
    # An engine day index on a week boundary; the 7-day blocks align to it.
    week_anchor: int = 0


@dataclass(frozen=True)
class MinWeeklyMinutesCost(_Scoped):
    """Shortfall below `minutes` in EVERY calendar week of the horizon (7-day blocks
    from `week_anchor`; an idle week costs the full threshold). Default: soft,
    weight 1."""

    name = "min_weekly_minutes_cost"
    label_en = "Min minutes per week"
    label_ko = "주간 최소 근무 시간"
    description_en = (
        "Shortfall below minutes (default 480) in every calendar week of 7 days from week_anchor (default day 0); "
        "an idle week costs the full amount. "
        "One unit of cost is one minute short; 0 means everyone reaches the weekly minimum."
    )
    description_ko = (
        "week_anchor(기본 0일)부터 7일씩 나눈 모든 주에서 배정 시간이 minutes(기본 480분)에 못 미치는 분을 "
        "더합니다. 근무가 없는 주는 minutes 전체를 셉니다. "
        "모자란 1분이 비용 1이며, 0이면 모두 주간 최소 시간을 채웁니다."
    )
    bounds = {"minutes": {"ge": 0}}
    minutes: int = 8 * 60
    week_anchor: int = 0


@dataclass(frozen=True)
class MinWeeklyRestDaysCost(_Scoped):
    """Worked days beyond ``7 - value`` in any calendar week (7-day blocks from day 0) —
    "at least `value` rest days per week". Default: hard, weight 1."""

    name = "min_weekly_rest_days_cost"
    label_en = "Min rest days per week"
    label_ko = "주간 최소 휴무일"
    description_en = (
        "Worked days beyond 7 - value in each calendar week of 7 days from day 0, "
        "that is fewer than value (default 1) days off; a day counts once even with several shifts. "
        "One unit of cost is one worked day too many; 0 means every week leaves value days off."
    )
    description_ko = (
        "0일부터 7일씩 나눈 주마다 근무일이 7 - value일을 넘는 일수, 즉 휴무일이 value(기본 1)일보다 모자란 "
        "일수를 더합니다. 하루에 근무가 여럿이어도 하루로 셉니다. "
        "한도를 넘은 근무일 하루가 비용 1이며, 0이면 모든 주에 value일 이상 쉽니다."
    )
    bounds = {"value": {"ge": 0, "le": 7}}
    value: int = 1


@dataclass(frozen=True)
class AssignmentCost(_Scoped):
    """Money: per (employee, shift) the `shift_costs[employee_name][shift_id]` entry if
    present, else `cost_per_hour` * hours, else `cost_per_shift`. Default: soft,
    weight 1."""

    name = "assignment_cost"
    label_en = "Assignment cost"
    label_ko = "배정 비용"
    description_en = (
        "Money spent on the roster: per assigned shift, the shift_costs[employee][shift] entry if there is one, "
        "else cost_per_hour times the shift's hours, else cost_per_shift. "
        "One unit of cost is one unit of money; 0 means the roster costs nothing (always so at the default rates of 0)."
    )
    description_ko = (
        "근무표에 드는 비용입니다. 배정된 근무마다 shift_costs[직원][근무] 값이 있으면 그 값을, 없으면 "
        "cost_per_hour에 근무 시간을 곱한 값을, 그것도 없으면 cost_per_shift를 더합니다. "
        "금액 1이 비용 1이며, 0이면 비용이 들지 않습니다(기본 단가 0이면 늘 0입니다)."
    )
    cost_per_hour: float = 0.0
    cost_per_shift: float = 0.0
    # {employee name: {shift id: cost}}
    shift_costs: dict[str, dict[str, float]] = field(default_factory=dict)


@dataclass(frozen=True)
class UnassignedShiftsCost(_EsConstraint):
    """1 per shift with no employee assigned (coverage guarantee; global). Default:
    hard, weight 1."""

    name = "unassigned_shifts_cost"
    label_en = "Shifts left unassigned"
    label_ko = "미배정 근무"
    description_en = (
        "Shifts left without an employee. One unit of cost is one empty shift; 0 means every shift is covered."
    )
    description_ko = "직원이 배정되지 않은 근무를 셉니다. 빈 근무 하나가 비용 1이며, 0이면 모든 근무가 채워졌습니다."


@dataclass(frozen=True)
class ShiftCountGapCost(_EsConstraint):
    """Busiest-vs-least-busy shift-count gap beyond `tolerance` (global). Default: soft,
    weight 1."""

    name = "shift_count_gap_cost"
    label_en = "Shift count gap"
    label_ko = "근무 수 격차"
    description_en = (
        "How far the busiest employee's shift count is above the least busy one's, beyond tolerance (default 0). "
        "One unit of cost is one shift of gap; 0 means the counts are within tolerance of each other."
    )
    description_ko = (
        "근무가 가장 많은 직원과 가장 적은 직원의 근무 수 차이가 tolerance(기본 0)를 넘는 만큼입니다. "
        "허용치를 넘는 근무 수 차이 1이 비용 1이며, 0이면 근무 수가 허용 범위 안에 있습니다."
    )
    bounds = {"tolerance": {"ge": 0}}
    tolerance: int = 0


@dataclass(frozen=True)
class WeeklyMinutesGapCost(_EsConstraint):
    """Per calendar week, the busiest-vs-least-busy gap of assigned minutes beyond
    `tolerance_minutes`, in HOURS (global; all employees compared). Default: soft,
    weight 1."""

    name = "weekly_minutes_gap_cost"
    label_en = "Weekly hours gap"
    label_ko = "주간 근무 시간 격차"
    description_en = (
        "Per calendar week of 7 days from day 0, the gap between the busiest and the least busy employee's assigned "
        "minutes beyond tolerance_minutes (default 120), in hours, summed over the weeks; everyone is compared, "
        "so an idle employee counts as 0. One unit of cost is one hour of excess gap; 0 means every week is within "
        "tolerance."
    )
    description_ko = (
        "0일부터 7일씩 나눈 주마다 가장 많이 일한 직원과 가장 적게 일한 직원의 배정 시간 차이가 "
        "tolerance_minutes(기본 120분)를 넘는 만큼을 시간 단위로 바꿔 모든 주에 대해 더합니다. 모든 직원을 "
        "비교하므로 일이 없는 직원은 0으로 셉니다. 초과 격차 1시간이 비용 1이며, 0이면 모든 주가 허용 범위 안에 "
        "있습니다."
    )
    bounds = {"tolerance_minutes": {"ge": 0}}
    tolerance_minutes: int = 120


@dataclass(frozen=True)
class ShiftCoverageCost(_EsConstraint):
    """Per (day, location) group, the count of assignees holding `worker_skill` (empty =
    anyone) outside [`min_count`, `max_count`] (max_count < 0 = no cap; global).
    Default: soft, weight 1.

    Scoped natively: ``shift_indices`` restrict which shifts form groups and
    ``worker_indices`` which employees count; here ``None`` OR an empty tuple
    means everyone / every shift."""

    name = "shift_coverage_cost"
    label_en = "Shift coverage"
    label_ko = "근무 인원 충족"
    description_en = (
        "Per day and location, the assigned shifts held by employees with worker_skill (empty: anyone) below "
        "min_count or above max_count (-1: no cap). "
        "One unit of cost is one person missing or too many; 0 means every day and location is staffed within range."
    )
    description_ko = (
        "날짜와 장소별로 worker_skill을 가진 직원(비우면 누구나)이 맡은 배정 근무 수가 min_count보다 적거나 "
        "max_count(-1이면 상한 없음)보다 많은 만큼을 더합니다. "
        "모자라거나 남는 한 명이 비용 1이며, 0이면 모든 날짜와 장소의 인원이 범위 안에 있습니다."
    )
    bounds = {"min_count": {"ge": 0}, "max_count": {"ge": -1}}
    worker_skill: str = ""
    min_count: int = 0
    max_count: int = -1
    worker_indices: tuple[int, ...] | None = None
    shift_indices: tuple[int, ...] | None = None


@dataclass(frozen=True)
class LocationRunLengthCost(_Scoped):
    """Each maximal run of days at `location` (empty = any work) within [`min_run`,
    `max_run`] (max_run < 0 = no cap); shorter/longer runs cost the shortfall/excess.
    Default: soft, weight 1."""

    name = "location_run_length_cost"
    label_en = "Location run length"
    label_ko = "장소 연속 근무 길이"
    description_en = (
        "Each run of consecutive days an employee works at location (empty: any work) should last min_run to "
        "max_run days (-1: no cap); the cost is the shortfall or excess per run. "
        "One unit of cost is one day; 0 means every run is within bounds."
    )
    description_ko = (
        "직원이 location(비우면 모든 근무)에서 연속으로 일한 묶음은 min_run일에서 max_run일(-1이면 상한 없음) "
        "사이여야 하며, 묶음마다 모자라거나 넘는 일수를 비용으로 셉니다. "
        "하루가 비용 1이며, 0이면 모든 묶음이 범위 안에 있습니다."
    )
    bounds = {"min_run": {"ge": 0}, "max_run": {"ge": -1}}
    location: str = ""
    min_run: int = 0
    max_run: int = -1
    # Whether a run reaching the end of the horizon waives its min-run shortfall
    # (it might continue past the schedule). Set False when the constraint stays in
    # force past the last scheduled day, so an end run shorter than min_run is
    # still a violation.
    waive_min_at_end: bool = True


@dataclass(frozen=True)
class RestAfterLocationRunCost(_Scoped):
    """After any run of `location` days, the worked days among the next `rest_days`
    days (which must be fully off). Default: hard, weight 1."""

    name = "rest_after_location_run_cost"
    label_en = "Rest after location run"
    label_ko = "장소 근무 후 휴식"
    description_en = (
        "After each run of days at location (empty: any work) the next rest_days (default 1) days must be fully off; "
        "the cost is the worked days inside those windows. "
        "One unit of cost is one day worked that should be off; 0 means every stint is followed by its rest."
    )
    description_ko = (
        "location(비우면 모든 근무)에서 연속으로 일한 뒤 이어지는 rest_days(기본 1)일은 완전히 쉬어야 하며, "
        "그 기간에 일한 날을 비용으로 셉니다. "
        "쉬어야 할 날에 일한 하루가 비용 1이며, 0이면 모든 근무 묶음 뒤에 휴식이 지켜집니다."
    )
    bounds = {"rest_days": {"ge": 1}}
    location: str = ""
    rest_days: int = 1


@dataclass(frozen=True)
class LocationRunGapCost(_Scoped):
    """Consecutive runs of `location` at least `min_gap` days apart; the shortfall per
    too-close pair. Default: soft, weight 1."""

    name = "location_run_gap_cost"
    label_en = "Location run gap"
    label_ko = "장소 근무 간격"
    description_en = (
        "Two consecutive runs of days at location (empty: any work) should be at least min_gap days apart; "
        "the cost is the missing days per pair of runs. "
        "One unit of cost is one day too close; 0 means the stints are far enough apart."
    )
    description_ko = (
        "location(비우면 모든 근무)에서 연속으로 일한 묶음 둘 사이는 min_gap일 이상 떨어져야 하며, 묶음 쌍마다 "
        "모자란 일수를 비용으로 셉니다. "
        "모자란 하루가 비용 1이며, 0이면 근무 묶음 사이 간격이 충분합니다."
    )
    bounds = {"min_gap": {"ge": 0}}
    location: str = ""
    min_gap: int = 0


@dataclass(frozen=True)
class WorkerLocationCountCost(_Scoped):
    """Per employee holding `worker_skill` (empty = all), the count of `location`
    shifts over the horizon outside [`min_count`, `max_count`] (max_count < 0 = no
    cap). Default: soft, weight 1."""

    name = "worker_location_count_cost"
    label_en = "Worker location count"
    label_ko = "직원별 장소 근무 수"
    description_en = (
        "Per employee with worker_skill (empty: everyone), the number of shifts at location (empty: any) over the "
        "horizon should be min_count to max_count (-1: no cap); pinned shifts do not count. "
        "One unit of cost is one shift short or over; 0 means everyone is within bounds."
    )
    description_ko = (
        "worker_skill을 가진 직원(비우면 모두)마다 계획 기간 동안 location(비우면 모든 장소)에서 맡은 근무 수가 "
        "min_count에서 max_count(-1이면 상한 없음) 사이여야 합니다. 고정 근무는 세지 않습니다. "
        "모자라거나 넘는 근무 하나가 비용 1이며, 0이면 모두 범위 안에 있습니다."
    )
    bounds = {"min_count": {"ge": 0}, "max_count": {"ge": -1}}
    location: str = ""
    worker_skill: str = ""
    min_count: int = 0
    max_count: int = -1


@dataclass(frozen=True)
class DayPatternCost(_Scoped):
    """1 per window matching an ordered day `pattern`: comma-separated tokens, each a
    location, "OFF" (off day), "*" (any day), "WORK" (any worked day) or "!x" (a
    worked day not at location x). Example: "Location A,OFF,Location B". Default:
    soft, weight 1."""

    name = "day_pattern_cost"
    label_en = "Forbidden day pattern"
    label_ko = "금지 근무 패턴"
    description_en = (
        "Occurrences of a forbidden sequence of days in an employee's roster. pattern is a comma-separated list of "
        "tokens: a location, OFF (no work), * (any day), WORK (any worked day) or !x (a worked day not at location x). "
        "One unit of cost is one matching window; 0 means the pattern never occurs."
    )
    description_ko = (
        "직원 근무표에 금지된 근무 패턴(연이은 날들의 순서)이 나타나는 횟수를 셉니다. "
        "pattern은 쉼표로 구분한 토큰 목록이며, 각 토큰은 장소, OFF(휴무), *(아무 날), WORK(근무한 날), "
        "!x(장소 x가 아닌 곳에서 근무한 날) 가운데 하나입니다. "
        "일치하는 구간 하나가 비용 1이며, 0이면 패턴이 나타나지 않습니다."
    )
    pattern: str = ""


@dataclass(frozen=True)
class TargetDaysOffCost(_Scoped):
    """Per employee, the shortfall below `min_count` days off among `target_days` (day
    indices, e.g. weekends / holidays). Default: soft, weight 1."""

    name = "target_days_off_cost"
    label_en = "Target days off"
    label_ko = "지정 휴무일"
    description_en = (
        "Per employee, at least min_count of target_days (day indices such as weekends and holidays) should be off; "
        "the cost is the shortfall. "
        "One unit of cost is one target day off missing; 0 means everyone gets enough of them off."
    )
    description_ko = (
        "직원마다 target_days(주말이나 공휴일 같은 날짜 번호) 가운데 적어도 min_count일은 쉬어야 하며, "
        "모자란 일수를 비용으로 셉니다. "
        "모자란 휴무일 하루가 비용 1이며, 0이면 모두 충분히 쉽니다."
    )
    bounds = {"min_count": {"ge": 0}}
    target_days: tuple[int, ...] = ()
    min_count: int = 0


@dataclass(frozen=True)
class WorkerDayCountInRangeCost(_Scoped):
    """Distinct worked days (at `location`; empty = any) in the day range [`lo`, `hi`]
    outside [`min_count`, `max_count`] (max_count < 0 = no cap). Usually scoped to
    one worker via ``worker_indices``: "off >= K over a window" == "worked <=
    window length - K". Default: soft, weight 1."""

    name = "worker_day_count_in_range_cost"
    label_en = "Worked days in a range"
    label_ko = "기간 내 근무일 수"
    description_en = (
        "Per employee, the distinct days worked (at location; empty: any) between days lo and hi should be min_count "
        "to max_count (-1: no cap); usually scoped to one employee and window. "
        "One unit of cost is one day short or over; 0 means within bounds."
    )
    description_ko = (
        "직원마다 lo일부터 hi일까지 location(비우면 모든 장소)에서 일한 날 수가 min_count에서 "
        "max_count(-1이면 상한 없음) 사이여야 하며, 하루에 근무가 여럿이어도 하루로 셉니다. "
        "보통 직원 한 명과 기간 하나로 범위를 정해 씁니다. "
        "모자라거나 넘는 하루가 비용 1이며, 0이면 범위 안에 있습니다."
    )
    bounds = {
        "lo": {"ge": 0, "le": MAX_DAY},
        "hi": {"ge": -1, "le": MAX_DAY},
        "min_count": {"ge": 0},
        "max_count": {"ge": -1},
    }
    location: str = ""  # empty = any work; else count only that location's days
    lo: int = 0
    hi: int = -1
    min_count: int = 0
    max_count: int = -1


@dataclass(frozen=True)
class LocationImbalanceCost(_EsConstraint):
    """Fairness of a per-employee count across employees holding `worker_skill` (empty =
    all): `location` shifts (empty = all work), or the days off among
    `off_target_days` when given. `metric` "ssd" (sqrt of squared deviations) or
    "gap" (max - min beyond `tolerance`; global). Default: soft, weight 1."""

    name = "location_imbalance_cost"
    label_en = "Location imbalance"
    label_ko = "장소 근무 불균형"
    description_en = (
        "How unevenly a count is spread over the employees with worker_skill (empty: everyone): shifts at location "
        "(empty: all work), or with off_target_days the days off among those days. metric 'ssd' is the square root "
        "of the summed squared deviations, 'gap' the max-min difference beyond tolerance. 0 means the counts are even."
    )
    description_ko = (
        "worker_skill을 가진 직원(비우면 모두) 사이에서 어떤 수가 얼마나 고르지 않은지 나타냅니다. 세는 대상은 "
        "location(비우면 모든 근무)의 근무 수이며, off_target_days를 주면 그 날들 가운데 쉰 날 수입니다. "
        "metric이 'ssd'이면 편차 제곱합의 제곱근, 'gap'이면 최댓값과 최솟값의 차이가 tolerance를 넘는 만큼입니다. "
        "0이면 고르게 나뉘었습니다."
    )
    bounds = {"tolerance": {"ge": 0}}
    location: str = ""
    worker_skill: str = ""
    metric: Literal["ssd", "gap"] = "ssd"
    tolerance: int = 0
    off_target_days: tuple[int, ...] = ()


@dataclass(frozen=True)
class WorkerPairingCost(_EsConstraint):
    """A directional worker pairing over the (``bucket_days``, ``bucket_locations``)
    buckets both workers are eligible for. ``penalty=False``: they should share the
    same shift, so a bucket where exactly one works it costs 1; ``penalty=True``:
    they should not, so a bucket where both work it costs 1. Raw >= 0 in both modes
    (not a reward). ``anchor`` / ``paired`` are engine worker indices (global).
    Default: soft, weight 1."""

    name = "worker_pairing_cost"
    label_en = "Worker pairing"
    label_ko = "직원 짝 근무"
    description_en = (
        "Over the given (bucket_days, bucket_locations) buckets, whether anchor and paired work together: with "
        "penalty=False they should share, so a bucket where only one of them works costs 1; with penalty=True they "
        "should not, so a bucket where both work costs 1. "
        "The raw cost is never negative; 0 means the pairing holds everywhere."
    )
    description_ko = (
        "bucket_days와 bucket_locations로 주어진 (날짜, 장소) 칸마다 anchor와 paired 직원이 함께 일하는지 봅니다. "
        "penalty=False이면 함께 일해야 하므로 한 명만 일한 칸이 비용 1이고, penalty=True이면 함께 일하면 안 되므로 "
        "둘 다 일한 칸이 비용 1입니다. 원시 비용은 음수가 아니며, 0이면 모든 칸에서 조건이 지켜집니다."
    )
    anchor: int = -1
    paired: int = -1
    bucket_days: tuple[int, ...] = ()
    bucket_locations: tuple[str, ...] = ()
    penalty: bool = False


@dataclass(frozen=True)
class DisruptionCost(Disruption):
    """Shifts with another employee than in a reference plan (minimal-disruption replanning). Default:
    soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a `models.ScheduleSolution` (or its dict),
    matched by shift and worker id: per employee, the shifts they had in the reference that went to
    someone else or were left unassigned. On the compiled path the reference is an `EmployeeSchedule`
    holding the earlier assignment, or one employee index per shift (-1 = none)."""

    bounds: ClassVar[dict[str, dict[str, float]]] = {}

    description_en = (
        "Shifts assigned to another employee than in the reference plan, or left unassigned, counted at the "
        "employee who had them. Shifts the reference leaves unassigned never count; 0 means every shift keeps "
        "its reference employee."
    )
    description_ko = (
        "기준 계획과 다른 직원에게 배정되었거나 미배정으로 남은 근무의 수로, 원래 맡았던 직원에게서 "
        "셉니다. 기준 계획에서 미배정이던 근무는 세지 않으며, 0이면 모든 근무가 기준 계획의 직원을 "
        "그대로 유지합니다."
    )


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


@dataclass(frozen=True)
class WeekendShareImbalanceCost(_Scoped, EnterpriseConstraint):
    """Enterprise: the spread of worked weekends across employees (global). Default: soft, weight 1."""

    name = "weekend_share_imbalance_cost"
    label_en = "Fair weekends"
    label_ko = "주말 근무 공평성"
    description_en = (
        "The gap between the employee who works the most weekends and the one who works the fewest (a weekend "
        "counts when any shift falls on its Saturday or Sunday; first_weekday says which weekday day 0 is, "
        "0 = Monday). One unit of cost is one weekend; 0 means everyone works as many weekends."
    )
    description_ko = (
        "주말 근무가 가장 많은 직원과 가장 적은 직원의 차이입니다. 토요일이나 일요일에 근무가 하나라도 있으면 그 주말을 "
        "일한 것으로 셉니다(first_weekday는 0일째의 요일, 0 = 월요일). 주말 하나가 비용 1이며, 0이면 모두 같은 수의 "
        "주말을 일합니다."
    )
    bounds = {"first_weekday": {"ge": 0, "le": 6}}
    first_weekday: int = 0


@dataclass(frozen=True)
class SplitWeekendCost(_Scoped, EnterpriseConstraint):
    """Enterprise: weekends with only one of the two days worked. Default: soft, weight 1."""

    name = "split_weekend_cost"
    label_en = "Whole weekends"
    label_ko = "온전한 주말"
    description_en = (
        "Weekends an employee works on exactly one of Saturday and Sunday, so that a weekend is either worked "
        "or free as a whole (first_weekday: the weekday of day 0, 0 = Monday). One unit of cost is one split "
        "weekend; 0 means nobody has a weekend cut in half."
    )
    description_ko = (
        "토요일과 일요일 가운데 하루만 일한 주말을 셉니다. 주말을 통째로 일하거나 통째로 쉬게 합니다(first_weekday는 "
        "0일째의 요일, 0 = 월요일). 반쪽 주말 하나가 비용 1이며, 0이면 아무도 주말이 반으로 나뉘지 않습니다."
    )
    bounds = {"first_weekday": {"ge": 0, "le": 6}}
    first_weekday: int = 0


@dataclass(frozen=True)
class BackwardRotationCost(_Scoped, EnterpriseConstraint):
    """Enterprise: a shift that starts earlier in the day than the one the day before. Default: soft, weight 1."""

    name = "backward_rotation_cost"
    label_en = "Forward rotation"
    label_ko = "정방향 교대"
    description_en = (
        "Pairs of consecutive worked days on which the second day's shift starts more than min_minutes earlier "
        "in the day than the first day's (an evening shift followed by a morning one). Rotating forward, "
        "morning to evening to night, is easier on sleep. One unit of cost is one such pair; 0 means every "
        "rotation goes forward."
    )
    description_ko = (
        "연이어 일한 두 날 가운데 둘째 날 근무가 첫째 날보다 하루 중 min_minutes 넘게 이르게 시작하는 경우를 셉니다"
        "(저녁 근무 다음 날 아침 근무). 아침에서 저녁, 밤으로 도는 정방향 교대가 수면에 덜 해롭습니다. 그런 경우 하나가 "
        "비용 1이며, 0이면 모든 교대가 정방향입니다."
    )
    bounds = {"min_minutes": {"ge": 0}}
    min_minutes: int = 0


@dataclass(frozen=True)
class MaxConsecutiveNightsCost(_Scoped, EnterpriseConstraint):
    """Enterprise: nights beyond `value` in a row. Default: hard, weight 1."""

    name = "max_consecutive_nights_cost"
    label_en = "Max consecutive nights"
    label_ko = "최대 연속 야간 근무"
    description_en = (
        "Nights beyond value (default 3) in each run of consecutive night shifts. A night shift starts at or "
        "after night_start_minute or before night_end_minute (minutes of the day; defaults 21:00 and 05:00). "
        "One unit of cost is one night too many; 0 means nobody works more than value nights in a row."
    )
    description_ko = (
        "연속 야간 근무 묶음마다 value(기본 3)를 넘는 밤의 수입니다. 야간 근무는 night_start_minute 이후나 "
        "night_end_minute 전에 시작하는 근무입니다(하루 중 분, 기본 21:00과 05:00). 초과한 밤 하나가 비용 1이며, "
        "0이면 아무도 value일 밤보다 길게 연속 야간 근무를 하지 않습니다."
    )
    kinds = {"night_start_minute": "minute", "night_end_minute": "minute"}
    default_level = "hard"
    bounds = {"value": {"ge": 1}}
    value: int = 3
    night_start_minute: int = 1260
    night_end_minute: int = 300


@dataclass(frozen=True)
class NightShareImbalanceCost(_Scoped, EnterpriseConstraint):
    """Enterprise: the spread of night shifts across employees (global). Default: soft, weight 1."""

    name = "night_share_imbalance_cost"
    label_en = "Fair nights"
    label_ko = "야간 근무 공평성"
    description_en = (
        "The gap between the employee with the most night shifts and the one with the fewest. A night shift "
        "starts at or after night_start_minute or before night_end_minute. One unit of cost is one night "
        "shift; 0 means everyone works as many nights."
    )
    description_ko = (
        "야간 근무가 가장 많은 직원과 가장 적은 직원의 차이입니다. 야간 근무는 night_start_minute 이후나 "
        "night_end_minute 전에 시작하는 근무입니다. 야간 근무 하나가 비용 1이며, 0이면 모두 같은 수의 야간 근무를 맡습니다."
    )
    kinds = {"night_start_minute": "minute", "night_end_minute": "minute"}
    night_start_minute: int = 1260
    night_end_minute: int = 300


@dataclass(frozen=True)
class MinSeniorPerDayCost(_Scoped, EnterpriseConstraint):
    """Enterprise: days with too few senior staff at work. Default: hard, weight 1."""

    name = "min_senior_per_day_cost"
    label_en = "Senior staff on duty"
    label_ko = "숙련자 배치"
    description_en = (
        "On every day with at least one assigned shift, how many of the senior_worker_indices employees are "
        "missing to reach min_count at work that day. One unit of cost is one missing senior on one day; 0 "
        "means every working day has enough experienced staff."
    )
    description_ko = (
        "배정된 근무가 있는 날마다 senior_worker_indices의 숙련 직원이 min_count명에 몇 명 모자라는지 셉니다. "
        "하루에 모자란 숙련자 한 명이 비용 1이며, 0이면 근무가 있는 모든 날에 숙련자가 충분합니다."
    )
    kinds = {"senior_worker_indices": "indices"}
    default_level = "hard"
    bounds = {"min_count": {"ge": 1}}
    senior_worker_indices: tuple[int, ...] = ()
    min_count: int = 1


@dataclass(frozen=True)
class ShiftStartVariationCost(_Scoped, EnterpriseConstraint):
    """Enterprise: how much an employee's start time moves within a week. Default: soft, weight 1."""

    name = "shift_start_variation_cost"
    label_en = "Stable start times"
    label_ko = "출근 시각 안정"
    description_en = (
        "Per employee and week (seven days from day 0), the minutes between the earliest and the latest start "
        "time of day of their shifts, so that a week keeps a regular rhythm. One unit of cost is one minute; 0 "
        "means everyone starts at the same time all week."
    )
    description_ko = (
        "직원별·주별(0일째부터 7일씩)로 근무 시작 시각 가운데 가장 이른 것과 가장 늦은 것의 차이(분)입니다. 한 주의 생활 "
        "리듬을 일정하게 합니다. 1분이 비용 1이며, 0이면 모두 한 주 내내 같은 시각에 출근합니다."
    )


@dataclass(frozen=True)
class MaxTotalMinutesCost(_Scoped, EnterpriseConstraint):
    """Enterprise: minutes beyond `value` over the whole schedule. Default: hard, weight 1."""

    name = "max_total_minutes_cost"
    label_en = "Max hours in the period"
    label_ko = "기간 최대 근무 시간"
    description_en = (
        "Minutes an employee works beyond value (default 9600, 160 hours) over the whole schedule, such as a "
        "monthly contract limit. One unit of cost is one minute over; 0 means nobody works more than value "
        "minutes in the period."
    )
    description_ko = (
        "직원이 일정 전체에서 value(기본 9600분, 160시간)를 넘겨 일한 분입니다. 월 계약 시간 같은 한도에 씁니다. "
        "1분 초과가 비용 1이며, 0이면 아무도 기간 동안 value분보다 많이 일하지 않습니다."
    )
    default_level = "hard"
    bounds = {"value": {"ge": 1}}
    value: int = 9600


@dataclass(frozen=True)
class MaxWorkingWeekendsCost(_Scoped, EnterpriseConstraint):
    """Enterprise: worked weekends beyond `value` over the schedule. Default: hard, weight 1."""

    name = "max_working_weekends_cost"
    label_en = "Max working weekends"
    label_ko = "최대 주말 근무 횟수"
    description_en = (
        "Weekends an employee works beyond value (default 2) over the whole schedule. A weekend counts when "
        "any shift starts on its Saturday or Sunday (first_weekday: the weekday of day 0, 0 = Monday). One "
        "unit of cost is one weekend too many; 0 means nobody works more than value weekends."
    )
    description_ko = (
        "직원이 일정 전체에서 value(기본 2)를 넘겨 일한 주말의 수입니다. 토요일이나 일요일에 시작하는 근무가 하나라도 "
        "있으면 그 주말을 일한 것으로 셉니다(first_weekday는 0일째의 요일, 0 = 월요일). 초과한 주말 하나가 비용 1이며, "
        "0이면 아무도 value번보다 많은 주말을 일하지 않습니다."
    )
    default_level = "hard"
    bounds = {"value": {"ge": 0}, "first_weekday": {"ge": 0, "le": 6}}
    value: int = 2
    first_weekday: int = 0


@dataclass(frozen=True)
class MaxConsecutiveWeekendsCost(_Scoped, EnterpriseConstraint):
    """Enterprise: worked weekends in a row beyond `value`. Default: soft, weight 1."""

    name = "max_consecutive_weekends_cost"
    label_en = "Max consecutive weekends"
    label_ko = "최대 연속 주말 근무"
    description_en = (
        "Weekends beyond value (default 2) in each run of worked weekends that follow one another week after "
        "week (a weekend counts when any shift starts on its Saturday or Sunday; first_weekday: the weekday of "
        "day 0, 0 = Monday). One unit of cost is one weekend too many; 0 means nobody works more than value "
        "weekends in a row."
    )
    description_ko = (
        "매주 이어지는 주말 근무 묶음마다 value(기본 2)를 넘는 주말의 수입니다. 토요일이나 일요일에 시작하는 근무가 "
        "하나라도 있으면 그 주말을 일한 것으로 셉니다(first_weekday는 0일째의 요일, 0 = 월요일). 초과한 주말 하나가 "
        "비용 1이며, 0이면 아무도 value주보다 길게 연속으로 주말에 일하지 않습니다."
    )
    bounds = {"value": {"ge": 1}, "first_weekday": {"ge": 0, "le": 6}}
    value: int = 2
    first_weekday: int = 0


@dataclass(frozen=True)
class IdenticalWeekendShiftCost(_Scoped, EnterpriseConstraint):
    """Enterprise: weekends whose Saturday and Sunday shifts differ. Default: soft, weight 1."""

    name = "identical_weekend_shift_cost"
    label_en = "Same shift on both weekend days"
    label_ko = "주말 양일 같은 근무"
    description_en = (
        "Weekends an employee works on both days where Saturday's and Sunday's shifts are not the same kind: "
        "they differ in location or in start time of day (first_weekday: the weekday of day 0, 0 = Monday). "
        "One unit of cost is one such weekend; 0 means every fully worked weekend keeps one kind of shift."
    )
    description_ko = (
        "직원이 토요일과 일요일 모두 일한 주말 가운데 두 날의 근무가 같은 종류가 아닌 주말을 셉니다. 근무 위치나 하루 중 "
        "시작 시각이 다르면 다른 종류입니다(first_weekday는 0일째의 요일, 0 = 월요일). 그런 주말 하나가 비용 1이며, "
        "0이면 양일 모두 일한 주말은 한 종류의 근무로만 채워집니다."
    )
    bounds = {"first_weekday": {"ge": 0, "le": 6}}
    first_weekday: int = 0


@dataclass(frozen=True)
class RollingWindowCost(_Scoped, EnterpriseConstraint):
    """Enterprise: work beyond `max_amount` in any `window_days` consecutive days. Default: hard, weight 1."""

    name = "rolling_window_cost"
    label_en = "Rolling window limit"
    label_ko = "이동 기간 한도"
    description_en = (
        "For every run of window_days consecutive days of the schedule (not only calendar weeks), the amount "
        "an employee works beyond max_amount in the chosen measure: minutes worked, days worked or shifts (a "
        "shift counts on the day it starts). The windows slide one day at a time from day 0 to the last day a "
        "shift starts on; a schedule shorter than window_days is one window. One unit of cost is one unit of "
        "the measure over, in one window; 0 means no window is over the limit."
    )
    description_ko = (
        "일정의 연속한 window_days일 구간마다(달력 주가 아니라 모든 구간), 직원이 고른 기준으로 max_amount를 넘겨 일한 "
        "양입니다. 기준은 근무 분(minutes), 근무 일수(days), 근무 수(shifts)이며 근무는 시작하는 날에 셉니다. 구간은 "
        "0일째부터 마지막 근무가 시작하는 날까지 하루씩 옮겨 가며, 일정이 window_days보다 짧으면 구간은 하나입니다. "
        "한 구간에서 기준 1을 넘는 것이 비용 1이며, 0이면 어느 구간도 한도를 넘지 않습니다."
    )
    kinds = {"measure": ("minutes", "days", "shifts")}
    default_level = "hard"
    bounds = {"window_days": {"ge": 1}, "max_amount": {"ge": 0}}
    measure: str = "minutes"
    window_days: int = 7
    max_amount: int = 2880


@dataclass(frozen=True)
class MinConsecutiveDaysOffCost(_Scoped, EnterpriseConstraint):
    """Enterprise: runs of days off shorter than `value`. Default: soft, weight 1."""

    name = "min_consecutive_days_off_cost"
    label_en = "Min consecutive days off"
    label_ko = "최소 연속 휴무일"
    description_en = (
        "For each run of days off between two worked days, the days it falls short of value (default 2), so "
        "that time off comes in blocks and not as single days. Days off before the first and after the last "
        "worked day are not judged. One unit of cost is one missing day; 0 means every break lasts at least "
        "value days."
    )
    description_ko = (
        "근무일 사이에 낀 휴무일 묶음마다 value(기본 2)에 모자라는 일수입니다. 휴무가 하루씩 흩어지지 않고 이어지게 합니다. "
        "첫 근무일 앞과 마지막 근무일 뒤의 휴무는 따지지 않습니다. 모자란 하루가 비용 1이며, 0이면 모든 휴무가 value일 "
        "이상 이어집니다."
    )
    bounds = {"value": {"ge": 1}}
    value: int = 2


@dataclass(frozen=True)
class WeeklyContinuousRestCost(_Scoped, EnterpriseConstraint):
    """Enterprise: weeks without a long enough uninterrupted rest. Default: hard, weight 1."""

    name = "weekly_continuous_rest_cost"
    label_en = "Weekly uninterrupted rest"
    label_ko = "주간 연속 휴식"
    description_en = (
        "Per employee and whole week (seven days from day 0, up to the last day a shift starts on; a shorter "
        "last week is left out), the minutes by which the longest stretch without work inside the week falls "
        "short of min_minutes (default 2100: 24 hours plus 11 hours of daily rest). One unit of cost is one "
        "missing minute; 0 means every week holds one rest of at least min_minutes."
    )
    description_ko = (
        "직원별·온전한 주별(0일째부터 7일씩, 마지막 근무가 시작하는 날까지; 7일이 안 되는 마지막 주는 뺍니다)로, 그 주 "
        "안에서 일하지 않은 가장 긴 구간이 min_minutes(기본 2100분: 24시간 + 일일 휴식 11시간)에 모자라는 분입니다. "
        "모자란 1분이 비용 1이며, 0이면 모든 주에 min_minutes 이상 이어진 휴식이 한 번은 있습니다."
    )
    default_level = "hard"
    bounds = {"min_minutes": {"ge": 1, "le": 10080}}
    min_minutes: int = 2100


@dataclass(frozen=True)
class MinTotalMinutesCost(_Scoped, EnterpriseConstraint):
    """Enterprise: minutes short of `value` over the whole schedule. Default: soft, weight 1."""

    name = "min_total_minutes_cost"
    label_en = "Min hours in the period"
    label_ko = "기간 최소 근무 시간"
    description_en = (
        "Minutes an employee's assigned work falls short of value (default 4800, 80 hours) over the whole "
        "schedule, such as contracted hours; an employee without any shift is short by value. One unit of "
        "cost is one missing minute; 0 means everyone reaches value minutes."
    )
    description_ko = (
        "직원의 배정 근무가 일정 전체에서 value(기본 4800분, 80시간)에 모자라는 분입니다. 계약 시간 같은 하한에 씁니다. "
        "근무가 하나도 없는 직원은 value만큼 모자랍니다. 모자란 1분이 비용 1이며, 0이면 모두 value분을 채웁니다."
    )
    bounds = {"value": {"ge": 1}}
    value: int = 4800


@dataclass(frozen=True)
class UndesiredShiftCost(_Scoped, EnterpriseConstraint):
    """Enterprise: shifts given to an employee who asked not to work them. Default: soft, weight 1."""

    name = "undesired_shift_cost"
    label_en = "Shift-off requests"
    label_ko = "근무 기피 요청"
    description_en = (
        "Assignments listed in pairs: each [employee index, shift index] names a shift that employee asked "
        "not to work (a single shift, finer than an undesired day). One unit of cost is one such assignment; "
        "0 means every shift-off request is granted."
    )
    description_ko = (
        "pairs에 적은 배정을 셉니다. [직원 색인, 근무 색인] 하나는 그 직원이 맡지 않기를 바란 근무입니다(기피일보다 "
        "세밀한, 근무 하나 단위의 요청). 그런 배정 하나가 비용 1이며, 0이면 모든 기피 요청이 받아들여집니다."
    )
    kinds = {"pairs": "index_pairs"}
    pairs: tuple[tuple[int, int], ...] = ()


@dataclass(frozen=True)
class ShiftNearDayOffCost(_Scoped, EnterpriseConstraint):
    """Enterprise: late shifts before, early shifts after a requested day off. Default: soft, weight 1."""

    name = "shift_near_day_off_cost"
    label_en = "Protect requested days off"
    label_ko = "휴무 요청일 앞뒤 보호"
    description_en = (
        "Shifts that eat into a day off the employee asked for: a shift on the day before that starts at or "
        "after late_start_minute, or one on the day after that starts before early_start_minute (minutes of "
        "the day; defaults 18:00 and 08:00). The days off are the employee's unavailable days, undesired days "
        "or both (days). One unit of cost is one such shift, counted once; 0 means no requested day off has a "
        "late shift before it or an early one after it."
    )
    description_ko = (
        "직원이 요청한 휴무일을 갉아먹는 근무를 셉니다. 휴무일 전날 late_start_minute 이후에 시작하는 근무, 또는 "
        "다음 날 early_start_minute 전에 시작하는 근무입니다(하루 중 분, 기본 18:00과 08:00). 휴무일은 직원의 근무 "
        "불가일(unavailable), 기피일(undesired), 또는 둘 다(both)이며 days로 고릅니다. 그런 근무 하나가 비용 1이고 "
        "한 번만 셉니다. 0이면 요청한 휴무일 앞에 늦은 근무도, 뒤에 이른 근무도 없습니다."
    )
    kinds = {
        "late_start_minute": "minute",
        "early_start_minute": "minute",
        "days": ("both", "unavailable", "undesired"),
    }
    late_start_minute: int = 1080
    early_start_minute: int = 480
    days: str = "both"


@dataclass(frozen=True)
class MaxDistinctLocationsCost(_Scoped, EnterpriseConstraint):
    """Enterprise: more locations per period than `value`. Default: soft, weight 1."""

    name = "max_distinct_locations_cost"
    label_en = "Locations per period"
    label_ko = "기간별 근무 위치 수"
    description_en = (
        "Per employee and period (a day, a week of seven days from day 0, or the whole schedule), the distinct "
        "locations of their shifts beyond value (default 1), for continuity at one site or ward. One unit of "
        "cost is one location too many in one period; 0 means nobody works at more than value locations in a "
        "period."
    )
    description_ko = (
        "직원별·기간별(하루 day, 0일째부터 7일씩의 주 week, 일정 전체 horizon)로 근무 위치의 가짓수가 value(기본 1)를 "
        "넘는 만큼입니다. 한 사업장이나 병동에 계속 배치하려 할 때 씁니다. 한 기간에 초과한 위치 하나가 비용 1이며, "
        "0이면 아무도 한 기간에 value곳보다 많은 위치에서 일하지 않습니다."
    )
    kinds = {"period": ("week", "day", "horizon")}
    bounds = {"value": {"ge": 1}}
    value: int = 1
    period: str = "week"


@dataclass(frozen=True)
class SiteChangeRestCost(_Scoped, EnterpriseConstraint):
    """Enterprise: too little time between two shifts at different locations. Default: hard, weight 1."""

    name = "site_change_rest_cost"
    label_en = "Time to change sites"
    label_ko = "근무지 이동 시간"
    description_en = (
        "For each pair of an employee's consecutive shifts (by start time) at different locations, the minutes "
        "the gap between the end of the first and the start of the second falls short of min_minutes (default "
        "60), the time to travel between sites; overlapping shifts are short by all of min_minutes. One unit "
        "of cost is one missing minute; 0 means every change of site leaves at least min_minutes."
    )
    description_ko = (
        "직원의 (시작 시각 순으로) 이어진 두 근무의 위치가 다를 때, 앞 근무의 끝과 뒤 근무의 시작 사이가 "
        "min_minutes(기본 60분, 근무지 사이 이동 시간)에 모자라는 분입니다. 겹치는 두 근무는 min_minutes 전부가 모자란 "
        "것으로 셉니다. 모자란 1분이 비용 1이며, 0이면 근무지를 옮길 때마다 min_minutes 이상의 여유가 있습니다."
    )
    default_level = "hard"
    bounds = {"min_minutes": {"ge": 1}}
    min_minutes: int = 60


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
