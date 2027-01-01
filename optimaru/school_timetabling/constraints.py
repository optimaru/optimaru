"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `st.solve(table)` scores every default constraint at its default weight. With a list,
only the listed constraints are scored::

    import optimaru.school_timetabling as st
    from optimaru.school_timetabling.constraints import ClassConflictCost, TeacherGapCost, get_constraints

    picks = [TeacherGapCost(weight=40) if c.name == "teacher_gap_cost" else c for c in get_constraints()]
    st.solve(table, constraints=picks)                                             # one default changed
    st.solve(table, constraints=[ClassConflictCost(), TeacherGapCost(weight=40)])  # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`st.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a time slot for
ClassConflictCost, TeacherConflictCost, DisallowedSlotCost, RoomCapacityCost, AvoidedPeriodCost and
NonPreferredPeriodCost; the others have one total. FixedSlotsCost and ParallelGroupsCost are always 0 and stay
hard.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Teacher gaps
plus their square beyond three a week::

    st.solve(table, constraints=[
        *get_constraints(),
        TeacherGapCost(weight=1, exponent=2, offset=3),
    ])

``st.constraint_costs(table, picks)`` keys the second pick ``"teacher_gap_cost#2"``. The names are also the keys
of ``Timetable.penalties`` and of a request's ``weights``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs
from ._core import canon, constraint_info

# In definition order, the order of the reference docs.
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

#: The recommended weight of a soft ``unassigned_lessons_cost`` (partial timetabling): the price of one unplaced
#: period, well above every other soft cost, so that every period that fits is placed. ``weight=None`` is still
#: 1 on either level::
#:
#:     UnassignedLessonsCost(level="soft", weight=UNASSIGNED_LESSONS_SOFT_WEIGHT)
UNASSIGNED_LESSONS_SOFT_WEIGHT: float = float(canon.UNASSIGNED_LESSONS_SOFT_WEIGHT)


def list_constraints() -> list[str]:
    """Every constraint name a selection accepts, in catalog order."""
    return list(canon.CONSTRAINT_NAMES)


#: One ready-made default instance each.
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
    """The spec classes that are soft by default, in catalog order, read from ``constraint_info()``. Without
    `DisruptionCost`, which is in no default set.
    """
    return tuple(_SPEC_BY_NAME[row.name] for row in _objective_rows())


def default_weights() -> dict[str, float]:
    """Soft constraint name -> its default weight, from ``constraint_info()``."""
    return {row.name: row.default_weight for row in _objective_rows()}


def _objective_rows() -> list:
    """The soft rows of ``constraint_info()`` in the default set (without `disruption_cost`)."""
    return [row for row in constraint_info() if row.default_level == "soft" and row.name in _SPEC_BY_NAME]


def spec_named(name: str, *, weight=None, level=None, exponent=1.0, offset=0.0, clip=True) -> Constraint:
    """The spec of the constraint ``name`` with these knobs; unknown names raise ValueError."""
    spec_class = _SPEC_BY_NAME.get(name) or {type(spec).name: type(spec) for spec in enterprise_constraints()}.get(name)
    if spec_class is None:
        raise ValueError(f"unknown constraint name: {name!r} (see list_constraints())")
    return spec_class(weight=weight, level=level, exponent=exponent, offset=offset, clip=clip)


# The Enterprise edition's constraints, solved on the optimaru API. This engine checks their parameters and
# raises optimaru.EnterpriseOnlyError when asked to score one.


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
    """The Enterprise edition's constraints of this use case, one ready-made instance each.

    An Enterprise account solves them on the optimaru API; this engine raises `optimaru.EnterpriseOnlyError` for
    them.
    """
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function as a list of specs: None = the default set, in list_constraints() order; a list replaces
    it::

        st.DecomposedCalculator(get_constraints())             # the defaults
        st.DecomposedCalculator(get_constraints([              # pick and choose
            ClassConflictCost(), TeacherGapCost(weight=40),
        ]))

    An empty list raises ValueError. A constraint listed several times is scored once per pick.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `st.constraint_costs(table)` returns. Fetch it once and rescore it with other weights::

        raw = st.constraint_costs(table)
        score(raw)                                              # default set
        score(raw, [*get_constraints(), TeacherGapCost(exponent=2, offset=3)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
