"""Canonical constraint specs — an API to build the cost function from plugins.

The default fast path (the monolithic incremental calculator) scores every
canonical constraint at its default weight. This module is the optional path
next to it: pick constraints one by one, change their weights, flip their
hard/soft level, shape their cost, drop some, then pass the selection to
``solve(table, constraints=...)``, ``models.solve_request(request, constraints=...)``
or ``DecomposedCalculator``.

The selection is :func:`get_constraints` — without an argument it is the
default set, and a list replaces it; a list reads one way, one class call per
constraint::

    import optimaru.school_timetabling as st
    from optimaru.school_timetabling.constraints import ClassConflictCost, TeacherGapCost, get_constraints

    st.solve(table, constraints=get_constraints())                 # defaults as they are
    st.solve(table, constraints=get_constraints([                  # only these two
        ClassConflictCost(), TeacherGapCost(weight=40),
    ]))

"The defaults with a small change" is a list built from the defaults::

    picks = [TeacherGapCost(weight=40) if c.name == "teacher_gap_cost" else c
             for c in get_constraints() if c.name != "teacher_workday_cost"]

Every spec takes the same five knobs:

- ``weight``   linear multiplier of the constraint's raw cost. ``None`` is the
               component's default weight (the C++ kDefaultWeight: 1 for the
               hard constraints, 20/3/30/10/5/1 for the six soft ones), never
               a weight stored anywhere else. ``st.constraint_info()`` reports
               the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping of the cost: ``weight * sign(c) *
               |c| ** exponent`` (per slot for the per-slot constraints, on the
               single total for the others). 2.0 = squared.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``sign(c) * max(0, |c| - offset) ** exponent``; ``False``
               shapes ``c - offset`` as it is, so a cost below the offset lowers
               the penalty (every slot of a per-slot constraint, an empty one
               included, is charged). With an offset it is refused on hard
               (``TeacherConflictCost`` and the other hard constraints by
               default, the structural ones included), because hard 0 must mean
               no violation.

A constraint may be picked several times in a list; each pick is scored on its
own with its own knobs and the picks add up. Teacher gaps plus their square
beyond three per week::

    st.solve(table, constraints=[
        *get_constraints(),
        TeacherGapCost(weight=1, exponent=2, offset=3),
    ])

``st.constraint_costs(table, picks)`` keys the second pick
``"teacher_gap_cost#2"``.

Names are the C++ component names in snake_case (``TeacherGapCost`` ->
``teacher_gap_cost``): the one name of each constraint in every layer —
``list_constraints()``, ``constraint_info()``, ``constraint_costs()``, the
CP-SAT reference, the ``Timetable.penalties`` keys and the request's ``weights``
keys. The module also carries ready-made default instances
(``teacher_gap_cost`` is ``TeacherGapCost()``, and so on).
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import enterprise_constraints as _enterprise_constraints
from ._core import canon, constraint_info

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.unassigned_lessons_cost import UnassignedLessonsCost
from ._constraints.class_conflict_cost import ClassConflictCost
from ._constraints.teacher_conflict_cost import TeacherConflictCost
from ._constraints.disallowed_slot_cost import DisallowedSlotCost
from ._constraints.room_capacity_cost import RoomCapacityCost
from ._constraints.course_max_periods_per_day_cost import CourseMaxPeriodsPerDayCost
from ._constraints.block_adjacency_cost import BlockAdjacencyCost
from ._constraints.teacher_max_periods_cost import TeacherMaxPeriodsCost
from ._constraints.teacher_max_consecutive_periods_cost import TeacherMaxConsecutivePeriodsCost
from ._constraints.teacher_gap_cost import TeacherGapCost
from ._constraints.teacher_workday_cost import TeacherWorkdayCost
from ._constraints.teacher_free_day_cost import TeacherFreeDayCost
from ._constraints.class_gap_cost import ClassGapCost
from ._constraints.avoided_period_cost import AvoidedPeriodCost
from ._constraints.non_preferred_period_cost import NonPreferredPeriodCost
from ._constraints.fixed_slots_cost import FixedSlotsCost
from ._constraints.parallel_groups_cost import ParallelGroupsCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.course_day_spread_cost import CourseDaySpreadCost
from ._constraints.late_subject_cost import LateSubjectCost
from ._constraints.teacher_room_change_cost import TeacherRoomChangeCost
from ._constraints.teacher_max_days_cost import TeacherMaxDaysCost
from ._constraints.class_last_period_cost import ClassLastPeriodCost
from ._constraints.teacher_daily_load_balance_cost import TeacherDailyLoadBalanceCost
from ._constraints.class_daily_periods_cost import ClassDailyPeriodsCost
from ._constraints.teacher_min_daily_periods_cost import TeacherMinDailyPeriodsCost
from ._constraints.class_late_start_cost import ClassLateStartCost
from ._constraints.teacher_interval_max_days_cost import TeacherIntervalMaxDaysCost
from ._constraints.class_interval_max_days_cost import ClassIntervalMaxDaysCost
from ._constraints.teacher_max_span_cost import TeacherMaxSpanCost
from ._constraints.class_max_span_cost import ClassMaxSpanCost
from ._constraints.teacher_max_gaps_cost import TeacherMaxGapsCost
from ._constraints.class_max_gaps_cost import ClassMaxGapsCost
from ._constraints.teacher_lunch_break_cost import TeacherLunchBreakCost
from ._constraints.class_lunch_break_cost import ClassLunchBreakCost
from ._constraints.teacher_gap_length_cost import TeacherGapLengthCost
from ._constraints.teacher_split_days_cost import TeacherSplitDaysCost
from ._constraints.teacher_period_balance_cost import TeacherPeriodBalanceCost
from ._constraints.course_min_days_between_cost import CourseMinDaysBetweenCost
from ._constraints.course_same_period_cost import CourseSamePeriodCost
from ._constraints.course_period_variety_cost import CoursePeriodVarietyCost
from ._constraints.unintended_double_cost import UnintendedDoubleCost
from ._constraints.course_pair_relation_cost import CoursePairRelationCost
from ._constraints.subject_daily_load_cost import SubjectDailyLoadCost
from ._constraints.subject_succession_cost import SubjectSuccessionCost
from ._constraints.standby_teacher_cost import StandbyTeacherCost
from ._constraints.class_teacher_daily_cost import ClassTeacherDailyCost
from ._constraints.block_across_break_cost import BlockAcrossBreakCost

# isort: on

adopt_spec_classes(globals())

__all__ = [
    "UNASSIGNED_LESSONS_SOFT_WEIGHT",
    "AvoidedPeriodCost",
    "BlockAcrossBreakCost",
    "BlockAdjacencyCost",
    "ClassConflictCost",
    "ClassDailyPeriodsCost",
    "ClassGapCost",
    "ClassIntervalMaxDaysCost",
    "ClassLastPeriodCost",
    "ClassLateStartCost",
    "ClassLunchBreakCost",
    "ClassMaxGapsCost",
    "ClassMaxSpanCost",
    "ClassTeacherDailyCost",
    "Constraint",
    "CourseDaySpreadCost",
    "CourseMaxPeriodsPerDayCost",
    "CourseMinDaysBetweenCost",
    "CoursePairRelationCost",
    "CoursePeriodVarietyCost",
    "CourseSamePeriodCost",
    "DisallowedSlotCost",
    "DisruptionCost",
    "FixedSlotsCost",
    "LateSubjectCost",
    "Level",
    "NonPreferredPeriodCost",
    "ParallelGroupsCost",
    "RoomCapacityCost",
    "Score",
    "StandbyTeacherCost",
    "SubjectDailyLoadCost",
    "SubjectSuccessionCost",
    "TeacherConflictCost",
    "TeacherDailyLoadBalanceCost",
    "TeacherFreeDayCost",
    "TeacherGapCost",
    "TeacherGapLengthCost",
    "TeacherIntervalMaxDaysCost",
    "TeacherLunchBreakCost",
    "TeacherMaxConsecutivePeriodsCost",
    "TeacherMaxDaysCost",
    "TeacherMaxGapsCost",
    "TeacherMaxPeriodsCost",
    "TeacherMaxSpanCost",
    "TeacherMinDailyPeriodsCost",
    "TeacherPeriodBalanceCost",
    "TeacherRoomChangeCost",
    "TeacherSplitDaysCost",
    "TeacherWorkdayCost",
    "UnassignedLessonsCost",
    "UnintendedDoubleCost",
    "avoided_period_cost",
    "block_across_break_cost",
    "block_adjacency_cost",
    "class_conflict_cost",
    "class_daily_periods_cost",
    "class_gap_cost",
    "class_interval_max_days_cost",
    "class_last_period_cost",
    "class_late_start_cost",
    "class_lunch_break_cost",
    "class_max_gaps_cost",
    "class_max_span_cost",
    "class_teacher_daily_cost",
    "course_day_spread_cost",
    "course_max_periods_per_day_cost",
    "course_min_days_between_cost",
    "course_pair_relation_cost",
    "course_period_variety_cost",
    "course_same_period_cost",
    "default_weights",
    "disallowed_slot_cost",
    "disruption_cost",
    "enterprise_constraints",
    "fixed_slots_cost",
    "get_constraints",
    "late_subject_cost",
    "list_constraints",
    "non_preferred_period_cost",
    "parallel_groups_cost",
    "room_capacity_cost",
    "score",
    "soft_specs",
    "spec_named",
    "standby_teacher_cost",
    "subject_daily_load_cost",
    "subject_succession_cost",
    "teacher_conflict_cost",
    "teacher_daily_load_balance_cost",
    "teacher_free_day_cost",
    "teacher_gap_cost",
    "teacher_gap_length_cost",
    "teacher_interval_max_days_cost",
    "teacher_lunch_break_cost",
    "teacher_max_consecutive_periods_cost",
    "teacher_max_days_cost",
    "teacher_max_gaps_cost",
    "teacher_max_periods_cost",
    "teacher_max_span_cost",
    "teacher_min_daily_periods_cost",
    "teacher_period_balance_cost",
    "teacher_room_change_cost",
    "teacher_split_days_cost",
    "teacher_workday_cost",
    "unassigned_lessons_cost",
    "unintended_double_cost",
]

#: The documented weight of ``unassigned_lessons_cost`` demoted to soft
#: (partial timetabling, the server's ``allow_partial``): the price of one
#: unplaced weekly period, well above every other soft term, so that every
#: period that fits is placed. C++ ``UnassignedLessonsCost::kSoftWeight``. It is
#: a recommendation, not a default — ``weight=None`` keeps the component
#: default (1) on either level::
#:
#:     UnassignedLessonsCost(level="soft", weight=UNASSIGNED_LESSONS_SOFT_WEIGHT)
UNASSIGNED_LESSONS_SOFT_WEIGHT: float = float(canon.UNASSIGNED_LESSONS_SOFT_WEIGHT)


def list_constraints() -> list[str]:
    """Every constraint name a selection accepts, in catalog order (``st.CONSTRAINT_NAMES``)."""
    return list(canon.CONSTRAINT_NAMES)


#: Ready-made default instances (``teacher_gap_cost`` is ``TeacherGapCost()``).
unassigned_lessons_cost = UnassignedLessonsCost()
class_conflict_cost = ClassConflictCost()
teacher_conflict_cost = TeacherConflictCost()
disallowed_slot_cost = DisallowedSlotCost()
room_capacity_cost = RoomCapacityCost()
course_max_periods_per_day_cost = CourseMaxPeriodsPerDayCost()
block_adjacency_cost = BlockAdjacencyCost()
teacher_max_periods_cost = TeacherMaxPeriodsCost()
teacher_max_consecutive_periods_cost = TeacherMaxConsecutivePeriodsCost()
teacher_gap_cost = TeacherGapCost()
teacher_workday_cost = TeacherWorkdayCost()
teacher_free_day_cost = TeacherFreeDayCost()
class_gap_cost = ClassGapCost()
avoided_period_cost = AvoidedPeriodCost()
non_preferred_period_cost = NonPreferredPeriodCost()
fixed_slots_cost = FixedSlotsCost()
parallel_groups_cost = ParallelGroupsCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    unassigned_lessons_cost,
    class_conflict_cost,
    teacher_conflict_cost,
    disallowed_slot_cost,
    room_capacity_cost,
    course_max_periods_per_day_cost,
    block_adjacency_cost,
    teacher_max_periods_cost,
    teacher_max_consecutive_periods_cost,
    teacher_gap_cost,
    teacher_workday_cost,
    teacher_free_day_cost,
    class_gap_cost,
    avoided_period_cost,
    non_preferred_period_cost,
    fixed_slots_cost,
    parallel_groups_cost,
)

_SPEC_BY_NAME: dict[str, type[Constraint]] = {type(spec).name: type(spec) for spec in _DEFAULTS}


def soft_specs() -> tuple[type[Constraint], ...]:
    """The spec classes that are soft by default, in catalog order — the terms of the objective.

    Read off ``constraint_info()`` (the C++ kDefaultLevel), so it follows a new
    soft component by itself. The catalog's last row, `DisruptionCost`, is no term of
    the objective: it is in no default set and needs a reference plan."""
    return tuple(_SPEC_BY_NAME[row.name] for row in _objective_rows())


def default_weights() -> dict[str, float]:
    """Soft constraint name -> its default weight (the C++ kDefaultWeight, via ``constraint_info()``)."""
    return {row.name: row.default_weight for row in _objective_rows()}


def _objective_rows() -> list:
    """The soft rows of ``constraint_info()`` in the default set: `disruption_cost` (soft, picked
    with a reference only) is left out by name."""
    return [row for row in constraint_info() if row.default_level == "soft" and row.name in _SPEC_BY_NAME]


def spec_named(name: str, *, weight=None, level=None, exponent=1.0, offset=0.0, clip=True) -> Constraint:
    """The spec of the constraint called ``name`` with the given knobs; unknown names raise ValueError."""
    spec_class = _SPEC_BY_NAME.get(name) or {type(spec).name: type(spec) for spec in enterprise_constraints()}.get(name)
    if spec_class is None:
        raise ValueError(f"unknown constraint name: {name!r} (see list_constraints())")
    return spec_class(weight=weight, level=level, exponent=exponent, offset=offset, clip=clip)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


course_day_spread_cost = CourseDaySpreadCost()
late_subject_cost = LateSubjectCost()
teacher_room_change_cost = TeacherRoomChangeCost()
teacher_max_days_cost = TeacherMaxDaysCost()
class_last_period_cost = ClassLastPeriodCost()
teacher_daily_load_balance_cost = TeacherDailyLoadBalanceCost()
class_daily_periods_cost = ClassDailyPeriodsCost()
teacher_min_daily_periods_cost = TeacherMinDailyPeriodsCost()
class_late_start_cost = ClassLateStartCost()
teacher_interval_max_days_cost = TeacherIntervalMaxDaysCost()
class_interval_max_days_cost = ClassIntervalMaxDaysCost()
teacher_max_span_cost = TeacherMaxSpanCost()
class_max_span_cost = ClassMaxSpanCost()
teacher_max_gaps_cost = TeacherMaxGapsCost()
class_max_gaps_cost = ClassMaxGapsCost()
teacher_lunch_break_cost = TeacherLunchBreakCost()
class_lunch_break_cost = ClassLunchBreakCost()
teacher_gap_length_cost = TeacherGapLengthCost()
teacher_split_days_cost = TeacherSplitDaysCost()
teacher_period_balance_cost = TeacherPeriodBalanceCost()
course_min_days_between_cost = CourseMinDaysBetweenCost()
course_same_period_cost = CourseSamePeriodCost()
course_period_variety_cost = CoursePeriodVarietyCost()
unintended_double_cost = UnintendedDoubleCost()
course_pair_relation_cost = CoursePairRelationCost()
subject_daily_load_cost = SubjectDailyLoadCost()
subject_succession_cost = SubjectSuccessionCost()
standby_teacher_cost = StandbyTeacherCost()
class_teacher_daily_cost = ClassTeacherDailyCost()
block_across_break_cost = BlockAcrossBreakCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function as a list of specs: ``None`` is the default set (all
    seventeen, in list_constraints() order); a list replaces it — only the
    listed constraints are scored::

        st.DecomposedCalculator(get_constraints())             # the defaults
        st.DecomposedCalculator(get_constraints([              # pick and choose
            ClassConflictCost(), TeacherGapCost(weight=40),
        ]))

    The same contract as the C++ ``applyConstraints``: an empty list is an error
    (not "the defaults"); a constraint named several times is scored once per
    pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Scores raw constraint costs with a selection — pure Python, the engine's arithmetic.

    ``costs`` is ``st.constraint_costs(table)`` (each constraint's raw cost
    per slot, or its single total, before weight / exponent / offset / level);
    ``constraints`` the selection (``None`` = the defaults). Equals the engine's
    score of the same assembly on the same table, without a solver. A second
    pick of a constraint reads the same raw costs with its own knobs::

        score(st.constraint_costs(table), [*get_constraints(), TeacherGapCost(exponent=2, offset=3)])
    """
    return score_costs(costs, get_constraints(constraints))
