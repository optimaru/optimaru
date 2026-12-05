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

from dataclasses import dataclass

from .._constraint import Constraint, Disruption, EnterpriseConstraint, Level, Score, score_costs, select
from .._constraint import enterprise_constraints as _enterprise_constraints
from ._core import canon, constraint_info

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


class UnassignedLessonsCost(Constraint):
    """Weekly periods left without a slot. Default: hard, weight 1.

    Demoting it with ``level="soft"`` gives **partial timetabling** (the CP-SAT
    reference's relaxed weekly-period counts): the search gains unassign moves,
    so "leave it out" becomes an option, and the unfilled periods are reported
    as ``penalties["unassigned_lessons_cost"]`` instead of a hard violation.
    The weight is then the price of one unassigned period: give it
    :data:`UNASSIGNED_LESSONS_SOFT_WEIGHT` (10000) — at the default 1 a lesson
    would be dropped to save a single teacher gap."""

    name = "unassigned_lessons_cost"
    label_en = "Unassigned lessons"
    label_ko = "미배정 수업"
    description_en = (
        "Weekly periods of a course that have no time slot. One unit of cost is one unplaced period; "
        "0 means every course gets all of its weekly periods."
    )
    description_ko = (
        "강좌의 주당 시수 가운데 시간이 배정되지 않은 수업 수입니다. 배정되지 않은 수업 1시간이 비용 1이며, "
        "0이면 모든 강좌가 주당 시수를 다 채운 것입니다."
    )


class ClassConflictCost(Constraint):
    """Pairs of one class's lessons at the same time. Default: hard, weight 1."""

    name = "class_conflict_cost"
    label_en = "Class double-booking"
    label_ko = "학급 중복 배정"
    description_en = (
        "Pairs of lessons of the same class placed in the same period (a parallel group counts once). "
        "One unit of cost is one clashing pair; 0 means no class has two lessons at once."
    )
    description_ko = (
        "같은 학급의 수업이 같은 교시에 겹친 쌍의 수입니다(분반 묶음은 한 수업으로 셉니다). "
        "겹친 한 쌍이 비용 1이며, 0이면 어느 학급도 한 교시에 수업이 둘 이상 없습니다."
    )


class TeacherConflictCost(Constraint):
    """Pairs of one teacher's lessons at the same time, team teaching included. Default: hard, weight 1."""

    name = "teacher_conflict_cost"
    label_en = "Teacher double-booking"
    label_ko = "교사 중복 배정"
    description_en = (
        "Pairs of lessons in the same period that share a teacher, counted once per shared teacher "
        "(team teaching included). One unit of cost is one clashing pair; 0 means no teacher stands in two "
        "lessons at once."
    )
    description_ko = (
        "같은 교시에 같은 교사가 맡은 수업 쌍의 수로, 공동 수업이면 겹친 교사마다 셉니다. "
        "겹친 한 쌍이 비용 1이며, 0이면 어느 교사도 한 교시에 두 수업을 맡지 않습니다."
    )


class DisallowedSlotCost(Constraint):
    """Lessons on a time their course may not use. Default: hard, weight 1.

    Forbidden slots and teacher/class unavailability are folded into one
    allowed-slot table by the conversion. Engine-only: the CP-SAT reference
    never creates a variable for such a time."""

    name = "disallowed_slot_cost"
    label_en = "Disallowed times"
    label_ko = "배정 불가 시간"
    description_en = (
        "Lessons placed on a time the course may not use: a forbidden slot, or a time a teacher or the "
        "class is unavailable. One unit of cost is one such lesson; 0 means every lesson sits on an allowed time."
    )
    description_ko = (
        "강좌가 쓸 수 없는 시간(금지 시간, 교사나 학급의 불가 시간)에 놓인 수업 수입니다. "
        "해당 수업마다 비용 1을 더하며, 0이면 모든 수업이 허용된 시간에 있습니다."
    )


class RoomCapacityCost(Constraint):
    """Special-room demand beyond the rooms of that type, per time. Default: hard, weight 1."""

    name = "room_capacity_cost"
    label_en = "Special-room capacity"
    label_ko = "특별실 수용량"
    description_en = (
        "Per special-room type and period, the lessons that need such a room beyond the rooms the school has. "
        "One unit of cost is one lesson without a room; 0 means every special-room lesson finds a room."
    )
    description_ko = (
        "특별실 종류와 교시마다 그 특별실이 필요한 수업 가운데 보유한 실 수를 넘는 수입니다. "
        "특별실을 배정받지 못한 수업 1개가 비용 1이며, 0이면 특별실이 필요한 수업이 모두 특별실을 배정받습니다."
    )


class CourseMaxPeriodsPerDayCost(Constraint):
    """Lessons of a course beyond its daily cap (max_periods_per_day). Default: hard, weight 1."""

    name = "course_max_periods_per_day_cost"
    label_en = "Course periods per day"
    label_ko = "강좌 일일 시수 상한"
    description_en = (
        "Per course and day, the lessons beyond the course's max_periods_per_day. One unit of cost is one "
        "lesson over the cap; 0 means no course exceeds its daily cap."
    )
    description_ko = (
        "강좌와 요일마다 max_periods_per_day를 넘긴 수업 수입니다. 상한을 넘은 수업 1개가 비용 1이며, "
        "0이면 어느 강좌도 하루 상한을 넘지 않습니다."
    )


class BlockAdjacencyCost(Constraint):
    """How far a block (block_periods consecutive periods) is broken. Default: hard, weight 1."""

    name = "block_adjacency_cost"
    label_en = "Consecutive blocks"
    label_ko = "연강 배치"
    description_en = (
        "For each block of consecutive periods, the missing adjacencies on one day plus one per member left "
        "out while the rest is placed. 0 means every block sits on one day in consecutive periods."
    )
    description_ko = (
        "연강 묶음마다 같은 날 바로 이어지지 못한 곳의 수에, 일부만 배정됐을 때 빠진 수업 수를 더합니다. "
        "0이면 모든 연강이 하루 안에 연달아 놓인 것입니다."
    )


class TeacherMaxPeriodsCost(Constraint):
    """A teacher's periods beyond the daily and weekly caps. Default: hard, weight 1."""

    name = "teacher_max_periods_cost"
    label_en = "Teacher period limits"
    label_ko = "교사 시수 상한"
    description_en = (
        "Per teacher, the periods beyond max_periods_per_day on each day plus the periods beyond "
        "max_periods_per_week in the week. One unit of cost is one period over a cap; 0 means every teacher "
        "is within both caps."
    )
    description_ko = (
        "교사마다 하루 max_periods_per_day를 넘긴 시수와 주 max_periods_per_week를 넘긴 시수를 더합니다. "
        "상한을 넘은 1시간이 비용 1이며, 0이면 모든 교사가 두 상한을 지킵니다."
    )


class TeacherMaxConsecutivePeriodsCost(Constraint):
    """Periods beyond a teacher's max_consecutive_periods in a row. Default: hard, weight 1."""

    name = "teacher_max_consecutive_periods_cost"
    label_en = "Teacher consecutive periods"
    label_ko = "교사 연속 수업 제한"
    description_en = (
        "Per teacher and day, the periods of each unbroken run beyond max_consecutive_periods. One unit of "
        "cost is one period over the limit; 0 means no teacher teaches longer runs than allowed."
    )
    description_ko = (
        "교사와 요일마다 쉬지 않고 이어진 수업이 max_consecutive_periods를 넘긴 시수입니다. "
        "넘긴 1시간이 비용 1이며, 0이면 어느 교사도 허용보다 길게 연달아 가르치지 않습니다."
    )


class TeacherGapCost(Constraint):
    """Idle periods inside a teacher's day. Default: soft, weight 20."""

    name = "teacher_gap_cost"
    label_en = "Teacher gaps"
    label_ko = "교사 공강"
    description_en = (
        "Free periods between a teacher's first and last lesson of a day, summed over teachers and days. "
        "One unit of cost is one idle period; 0 means every teacher's day is one compact run."
    )
    description_ko = (
        "교사의 하루 첫 수업과 마지막 수업 사이에 빈 교시 수를 교사와 요일에 걸쳐 더합니다. "
        "빈 교시 1개가 비용 1이며, 0이면 모든 교사의 하루가 빈틈없이 이어집니다."
    )


class TeacherWorkdayCost(Constraint):
    """(teacher, day) pairs with any lesson. Default: soft, weight 3."""

    name = "teacher_workday_cost"
    label_en = "Teacher workdays"
    label_ko = "교사 출근일"
    description_en = (
        "The days each teacher has at least one lesson, summed over teachers. One unit of cost is one "
        "teacher-day; it pulls each teacher's lessons onto fewer days (0 only without lessons)."
    )
    description_ko = (
        "교사마다 수업이 하나라도 있는 요일 수를 모두 더합니다. 교사의 출근 하루가 비용 1이며, "
        "수업을 더 적은 요일로 모으게 합니다(수업이 없을 때만 0입니다)."
    )


class TeacherFreeDayCost(Constraint):
    """Worked requested free days: teacher-days with lessons on a preferred free day. Default: soft, weight 30."""

    name = "teacher_free_day_cost"
    label_en = "Worked requested free days"
    label_ko = "희망 공강일 출근"
    description_en = (
        "Days a teacher asked to keep free (preferred_free_days) on which they still have a lesson. "
        "One unit of cost is one worked requested free day; 0 means every requested free day stays free."
    )
    description_ko = (
        "교사가 비워 두기를 희망한 요일(preferred_free_days)에 수업이 잡힌 날 수입니다. "
        "희망 공강일에 출근하는 하루가 비용 1이며, 0이면 희망 공강일이 모두 비어 있습니다."
    )


class ClassGapCost(Constraint):
    """Idle periods inside a class's day. Default: soft, weight 10."""

    name = "class_gap_cost"
    label_en = "Class gaps"
    label_ko = "학급 공강"
    description_en = (
        "Free periods between a class's first and last lesson of a day, summed over classes and days. "
        "One unit of cost is one idle period; 0 means every class day is one compact run."
    )
    description_ko = (
        "학급의 하루 첫 수업과 마지막 수업 사이에 빈 교시 수를 학급과 요일에 걸쳐 더합니다. "
        "빈 교시 1개가 비용 1이며, 0이면 모든 학급의 하루가 빈틈없이 이어집니다."
    )


class AvoidedPeriodCost(Constraint):
    """Lessons in a period their subject avoids. Default: soft, weight 5.

    A parallel group counts once per member subject."""

    name = "avoided_period_cost"
    label_en = "Avoided periods"
    label_ko = "기피 교시"
    description_en = (
        "Lessons placed in a period their subject lists in avoided_periods (a parallel group counts once per "
        "member course). One unit of cost is one such lesson; 0 means no lesson sits in an avoided period."
    )
    description_ko = (
        "과목이 avoided_periods로 피하려는 교시에 놓인 수업 수입니다(분반 묶음은 강좌마다 셉니다). "
        "해당 수업마다 비용 1을 더하며, 0이면 기피 교시에 놓인 수업이 없습니다."
    )


class NonPreferredPeriodCost(Constraint):
    """Lessons outside their subject's preferred periods, when it has some. Default: soft, weight 1."""

    name = "non_preferred_period_cost"
    label_en = "Non-preferred periods"
    label_ko = "선호 교시 이탈"
    description_en = (
        "Lessons whose subject lists preferred_periods but that sit in another period (a subject without "
        "preferences never counts). One unit of cost is one such lesson; 0 means every lesson with a "
        "preference sits in a preferred period."
    )
    description_ko = (
        "과목에 preferred_periods가 있는데 그 밖의 교시에 놓인 수업 수입니다(선호가 없는 과목은 세지 않습니다). "
        "해당 수업마다 비용 1을 더하며, 0이면 선호 교시가 있는 수업이 모두 선호 교시에 놓입니다."
    )


class FixedSlotsCost(Constraint):
    """Lessons off their course's fixed slots. Default: hard, weight 1; structural, not flippable.

    Always 0 in the engine: every fixed slot becomes a pinned lesson the
    search never moves. ``level="soft"`` is refused."""

    name = "fixed_slots_cost"
    label_en = "Fixed slots"
    label_ko = "고정 시간"
    description_en = (
        "Lessons of a course that are not at the course's fixed_slots. The engine pins every fixed lesson, "
        "so the cost is 0 by construction; it cannot be made soft."
    )
    description_ko = (
        "강좌의 fixed_slots에 놓이지 않은 수업 수입니다. 엔진은 고정 수업을 그 시간에 묶어 두므로 "
        "비용은 늘 0이며, 소프트 제약으로 바꿀 수 없습니다."
    )


class ParallelGroupsCost(Constraint):
    """Sections of one parallel group at different times. Default: hard, weight 1; structural, not flippable.

    Always 0 in the engine: a parallel group is merged into one lesson per
    weekly period. ``level="soft"`` is refused."""

    name = "parallel_groups_cost"
    label_en = "Parallel groups"
    label_ko = "분반 동시 배치"
    description_en = (
        "Sections of one parallel_group (a class split into groups taught at the same time) placed at "
        "different times. The engine merges each group into one lesson, so the cost is 0 by construction; "
        "it cannot be made soft."
    )
    description_ko = (
        "같은 parallel_group(한 학급을 나눠 동시에 수업하는 분반)의 수업이 서로 다른 시간에 놓인 수입니다. "
        "엔진은 분반을 한 수업으로 합치므로 비용은 늘 0이며, 소프트 제약으로 바꿀 수 없습니다."
    )


class DisruptionCost(Disruption):
    """Weekly periods at another time than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a `TimetableResultModel` (or its dict, or any
    ``{"lessons": [...]}``) on the request path, matched by course id and slot (day, period), or a solved
    `Timetable` of the same problem on the compiled path: per time slot, the lessons (weekly periods of a
    course or parallel group) the reference placed there that are now at another time or unassigned."""

    description_en = (
        "Weekly periods of a course (or parallel group) placed at another time than in the reference plan, or "
        "left unassigned, counted at the time slot they left. Periods the reference does not place never count; 0 "
        "means every lesson keeps its reference time."
    )
    description_ko = (
        "기준 계획과 다른 시간에 배정되었거나 미배정으로 남은 강좌(또는 분반 묶음)의 수업 수로, 수업이 "
        "떠난 시간(요일과 교시)에서 셉니다. 기준 계획에서 시간이 없던 수업은 세지 않으며, 0이면 모든 "
        "수업이 기준 계획의 시간을 그대로 유지합니다."
    )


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


@dataclass(frozen=True)
class CourseDaySpreadCost(EnterpriseConstraint):
    """Enterprise: courses whose lessons crowd into too few days. Default: soft, weight 1."""

    name = "course_day_spread_cost"
    label_en = "Spread over the week"
    label_ko = "요일 분산"
    description_en = (
        "For every course, how many days short its lessons fall of the most they could spread over (one day "
        "per lesson, up to the days of the week), so that a subject is met regularly rather than in a block. "
        "One unit of cost is one missing day; 0 means every course is spread as widely as it can be."
    )
    description_ko = (
        "수업마다 펼칠 수 있는 최대 요일 수(수업 하나에 하루, 주의 요일 수까지)에 몇 날이 모자라는지 셉니다. 과목을 몰아서가 "
        "아니라 고르게 만나게 합니다. 모자란 하루가 비용 1이며, 0이면 모든 수업이 가능한 한 넓게 퍼집니다."
    )


@dataclass(frozen=True)
class LateSubjectCost(EnterpriseConstraint):
    """Enterprise: lessons of demanding subjects after a given period. Default: soft, weight 1."""

    name = "late_subject_cost"
    label_en = "Demanding subjects early"
    label_ko = "집중 과목 오전 배치"
    description_en = (
        "Lessons of the listed subjects (subject ids) placed after latest_period of the day, so that demanding "
        "subjects such as mathematics come while students are fresh. One unit of cost is one such lesson; 0 "
        "means every listed subject is taught by latest_period."
    )
    description_ko = (
        "subjects에 적은 과목(과목 id)의 수업이 latest_period 교시보다 뒤에 놓인 경우를 셉니다. 수학처럼 집중이 필요한 "
        "과목을 학생이 덜 지쳤을 때 배치합니다. 그런 수업 하나가 비용 1이며, 0이면 적은 과목이 모두 latest_period 안에 있습니다."
    )
    kinds = {"subjects": "labels", "latest_period": "count"}
    subjects: tuple[str, ...] = ()
    latest_period: int = 4


@dataclass(frozen=True)
class TeacherRoomChangeCost(EnterpriseConstraint):
    """Enterprise: a teacher changing rooms between back-to-back lessons. Default: soft, weight 1."""

    name = "teacher_room_change_cost"
    label_en = "Teacher room changes"
    label_ko = "교사 교실 이동"
    description_en = (
        "Times a teacher moves to another room between two lessons in consecutive periods of a day. One unit "
        "of cost is one move; 0 means no teacher changes rooms between back-to-back lessons."
    )
    description_ko = (
        "교사가 하루 중 연달은 두 교시의 수업 사이에 다른 교실로 옮기는 횟수입니다. 이동 한 번이 비용 1이며, 0이면 "
        "어느 교사도 연속 수업 사이에 교실을 바꾸지 않습니다."
    )


@dataclass(frozen=True)
class TeacherMaxDaysCost(EnterpriseConstraint):
    """Enterprise: days a teacher teaches beyond `value`. Default: hard, weight 1."""

    name = "teacher_max_days_cost"
    label_en = "Teacher working days"
    label_ko = "교사 출근 일수"
    description_en = (
        "Days with at least one lesson beyond value for each listed teacher (teacher ids; empty = every "
        "teacher), for part-time staff. One unit of cost is one day too many; 0 means every listed teacher "
        "comes in on at most value days."
    )
    description_ko = (
        "teachers에 적은 교사(교사 id, 비우면 모든 교사)마다 수업이 있는 날이 value를 넘는 일수입니다. 시간제 교사에 "
        "씁니다. 초과한 하루가 비용 1이며, 0이면 적은 교사가 모두 value일 이하로 출근합니다."
    )
    kinds = {"teachers": "labels", "value": "count"}
    default_level = "hard"
    teachers: tuple[str, ...] = ()
    value: int = 3


@dataclass(frozen=True)
class ClassLastPeriodCost(EnterpriseConstraint):
    """Enterprise: lessons of a class after its last period. Default: hard, weight 1."""

    name = "class_last_period_cost"
    label_en = "Class day length"
    label_ko = "학급 하교 시간"
    description_en = (
        "Lessons of the listed class groups (class ids; empty = every class) placed after last_period, such as "
        "younger grades that finish early. One unit of cost is one such lesson; 0 means every listed class is "
        "done by last_period."
    )
    description_ko = (
        "classes에 적은 학급(학급 id, 비우면 모든 학급)의 수업이 last_period 교시보다 뒤에 놓인 경우를 셉니다. "
        "일찍 끝나는 저학년 같은 경우에 씁니다. 그런 수업 하나가 비용 1이며, 0이면 적은 학급이 모두 last_period 안에 끝납니다."
    )
    kinds = {"classes": "labels", "last_period": "count"}
    default_level = "hard"
    classes: tuple[str, ...] = ()
    last_period: int = 5


@dataclass(frozen=True)
class TeacherDailyLoadBalanceCost(EnterpriseConstraint):
    """Enterprise: uneven teaching days for a teacher. Default: soft, weight 1."""

    name = "teacher_daily_load_balance_cost"
    label_en = "Even teaching days"
    label_ko = "교사 일별 수업 균형"
    description_en = (
        "Per teacher, the gap between their fullest and their lightest teaching day (days without lessons "
        "left out), so that no day is overloaded. One unit of cost is one period; 0 means every teacher "
        "teaches as many periods on each of their days."
    )
    description_ko = (
        "교사마다 수업이 가장 많은 날과 가장 적은 날(수업 없는 날 제외)의 교시 수 차이입니다. 하루에 수업이 몰리지 않게 합니다. "
        "한 교시가 비용 1이며, 0이면 모든 교사가 출근하는 날마다 같은 수의 수업을 합니다."
    )


@dataclass(frozen=True)
class ClassDailyPeriodsCost(EnterpriseConstraint):
    """Enterprise: a class's periods on a day outside [min_per_day, max_per_day]. Default: soft, weight 1."""

    name = "class_daily_periods_cost"
    label_en = "Class periods per day"
    label_ko = "학급 일일 교시 수"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class) and each day it has a lesson, the periods "
        "with a lesson above max_per_day (None = no cap) plus the periods short of min_per_day. One unit of cost is one "
        "period; 0 means every listed class has between min_per_day and max_per_day periods on each of its days."
    )
    description_ko = (
        "classes에 적은 학급(학급 id, 비우면 모든 학급)마다, 수업이 있는 날의 수업 교시 수가 "
        "max_per_day(None이면 상한 없음)를 넘는 만큼과 min_per_day에 모자라는 만큼을 더합니다. "
        "한 교시가 비용 1이며, 0이면 적은 학급이 수업 있는 날마다 min_per_day 이상 max_per_day "
        "이하로 수업합니다."
    )
    kinds = {"classes": "labels", "min_per_day": "whole", "max_per_day": "count"}
    ordered = (("min_per_day", "max_per_day"),)
    classes: tuple[str, ...] = ()
    min_per_day: int = 0
    max_per_day: int | None = 6


@dataclass(frozen=True)
class TeacherMinDailyPeriodsCost(EnterpriseConstraint):
    """Enterprise: teaching days with fewer than `min_periods` periods. Default: soft, weight 1."""

    name = "teacher_min_daily_periods_cost"
    label_en = "Teacher minimum periods per day"
    label_ko = "교사 일일 최소 교시"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher) and each day they teach, the periods short "
        "of min_periods, so that nobody comes in for a single lesson. One unit of cost is one missing period; 0 means "
        "every listed teacher teaches at least min_periods periods on each of their days."
    )
    description_ko = (
        "teachers에 적은 교사(교사 id, 비우면 모든 교사)마다, 수업이 있는 날의 수업 교시 수가 "
        "min_periods에 모자라는 만큼을 셉니다. 한 시간만 가르치러 출근하는 날을 줄입니다. 모자란 한 교시가 "
        "비용 1이며, 0이면 적은 교사가 출근하는 날마다 min_periods 교시 이상 가르칩니다."
    )
    kinds = {"teachers": "labels", "min_periods": "count"}
    teachers: tuple[str, ...] = ()
    min_periods: int = 2


@dataclass(frozen=True)
class ClassLateStartCost(EnterpriseConstraint):
    """Enterprise: days a class starts after `first_period`, beyond `max_late_starts` a week. Default: soft, weight 1."""

    name = "class_late_start_cost"
    label_en = "Class late starts"
    label_ko = "학급 늦은 등교"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class), the days whose first lesson is after "
        "first_period, beyond max_late_starts a week. One unit of cost is one late start too many; 0 means every listed "
        "class starts by first_period on all but max_late_starts of its days."
    )
    description_ko = (
        "classes에 적은 학급(학급 id, 비우면 모든 학급)마다, 첫 수업이 first_period 교시보다 늦게 "
        "시작하는 날이 주당 max_late_starts를 넘는 일수입니다. 넘은 하루가 비용 1이며, 0이면 적은 "
        "학급이 max_late_starts일을 빼고는 모두 first_period 교시까지 수업을 시작합니다."
    )
    kinds = {"classes": "labels", "first_period": "count", "max_late_starts": "whole"}
    classes: tuple[str, ...] = ()
    first_period: int = 1
    max_late_starts: int = 0


@dataclass(frozen=True)
class TeacherIntervalMaxDaysCost(EnterpriseConstraint):
    """Enterprise: days a teacher teaches inside a period range, beyond `max_days`. Default: hard, weight 1."""

    name = "teacher_interval_max_days_cost"
    label_en = "Teacher days in a period range"
    label_ko = "교사 특정 교시대 일수"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher), the days with a lesson in the periods "
        "first_period to last_period (None = the end of the day) beyond max_days, such as at most two afternoons a week. "
        "One unit of cost is one day too many; 0 means every listed teacher teaches in that range on at most max_days "
        "days."
    )
    description_ko = (
        "teachers에 적은 교사(교사 id, 비우면 모든 교사)마다, first_period 교시부터 "
        "last_period 교시(None이면 하루 끝)까지에 수업이 있는 날이 max_days를 넘는 일수입니다. "
        "'오후 수업은 주 2일까지' 같은 조건입니다. 넘은 하루가 비용 1이며, 0이면 적은 교사가 그 교시대에 "
        "max_days일 이하로 가르칩니다."
    )
    kinds = {"teachers": "labels", "first_period": "count", "last_period": "count", "max_days": "whole"}
    default_level = "hard"
    ordered = (("first_period", "last_period"),)
    teachers: tuple[str, ...] = ()
    first_period: int = 5
    last_period: int | None = None
    max_days: int = 2


@dataclass(frozen=True)
class ClassIntervalMaxDaysCost(EnterpriseConstraint):
    """Enterprise: days a class has lessons inside a period range, beyond `max_days`. Default: hard, weight 1."""

    name = "class_interval_max_days_cost"
    label_en = "Class days in a period range"
    label_ko = "학급 특정 교시대 일수"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class), the days with a lesson in the periods "
        "first_period to last_period (None = the end of the day) beyond max_days, such as a seventh period on one day "
        "only. One unit of cost is one day too many; 0 means every listed class has lessons in that range on at most "
        "max_days days."
    )
    description_ko = (
        "classes에 적은 학급(학급 id, 비우면 모든 학급)마다, first_period 교시부터 "
        "last_period 교시(None이면 하루 끝)까지에 수업이 있는 날이 max_days를 넘는 일수입니다. "
        "'7교시는 주 1일만' 같은 조건입니다. 넘은 하루가 비용 1이며, 0이면 적은 학급이 그 교시대에 "
        "max_days일 이하로 수업합니다."
    )
    kinds = {"classes": "labels", "first_period": "count", "last_period": "count", "max_days": "whole"}
    default_level = "hard"
    ordered = (("first_period", "last_period"),)
    classes: tuple[str, ...] = ()
    first_period: int = 7
    last_period: int | None = None
    max_days: int = 1


@dataclass(frozen=True)
class TeacherMaxSpanCost(EnterpriseConstraint):
    """Enterprise: periods from a teacher's first to last lesson of a day, beyond `max_span`. Default: soft, weight 1."""

    name = "teacher_max_span_cost"
    label_en = "Teacher day span"
    label_ko = "교사 하루 체류 시간"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher) and each day, the periods from the first "
        "lesson to the last one (both counted, idle periods between included) beyond max_span. One unit of cost is one "
        "period; 0 means no listed teacher's day stretches over more than max_span periods."
    )
    description_ko = (
        "teachers에 적은 교사(교사 id, 비우면 모든 교사)마다, 하루의 첫 수업부터 마지막 수업까지의 교시 "
        "수(양 끝과 사이 공강 포함)가 max_span을 넘는 만큼입니다. 한 교시가 비용 1이며, 0이면 적은 교사의 "
        "하루가 max_span 교시를 넘지 않습니다."
    )
    kinds = {"teachers": "labels", "max_span": "count"}
    teachers: tuple[str, ...] = ()
    max_span: int = 6


@dataclass(frozen=True)
class ClassMaxSpanCost(EnterpriseConstraint):
    """Enterprise: periods from a class's first to last lesson of a day, beyond `max_span`. Default: soft, weight 1."""

    name = "class_max_span_cost"
    label_en = "Class day span"
    label_ko = "학급 하루 체류 시간"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class) and each day, the periods from the first "
        "lesson to the last one (both counted, idle periods between included) beyond max_span. One unit of cost is one "
        "period; 0 means no listed class's day stretches over more than max_span periods."
    )
    description_ko = (
        "classes에 적은 학급(학급 id, 비우면 모든 학급)마다, 하루의 첫 수업부터 마지막 수업까지의 교시 "
        "수(양 끝과 사이 공강 포함)가 max_span을 넘는 만큼입니다. 한 교시가 비용 1이며, 0이면 적은 학급의 "
        "하루가 max_span 교시를 넘지 않습니다."
    )
    kinds = {"classes": "labels", "max_span": "count"}
    classes: tuple[str, ...] = ()
    max_span: int = 6


@dataclass(frozen=True)
class TeacherMaxGapsCost(EnterpriseConstraint):
    """Enterprise: a teacher's idle periods beyond a daily and a weekly allowance. Default: soft, weight 1."""

    name = "teacher_max_gaps_cost"
    label_en = "Teacher idle periods limit"
    label_ko = "교사 공강 한도"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher), the idle periods between lessons of a day "
        "beyond max_per_day (None = no daily allowance), plus the idle periods of the week beyond max_per_week (None = no "
        "weekly allowance). One unit of cost is one idle period too many; 0 means every listed teacher stays within both "
        "allowances."
    )
    description_ko = (
        "teachers에 적은 교사(교사 id, 비우면 모든 교사)마다, 하루의 수업 사이 공강이 "
        "max_per_day(None이면 일일 한도 없음)를 넘는 만큼과 한 주의 공강 합이 "
        "max_per_week(None이면 주간 한도 없음)를 넘는 만큼을 더합니다. 넘은 공강 한 교시가 비용 "
        "1이며, 0이면 적은 교사가 두 한도 안에 있습니다."
    )
    kinds = {"teachers": "labels", "max_per_day": "whole", "max_per_week": "whole"}
    teachers: tuple[str, ...] = ()
    max_per_day: int | None = 1
    max_per_week: int | None = None


@dataclass(frozen=True)
class ClassMaxGapsCost(EnterpriseConstraint):
    """Enterprise: a class's idle periods beyond a daily and a weekly allowance. Default: soft, weight 1."""

    name = "class_max_gaps_cost"
    label_en = "Class idle periods limit"
    label_ko = "학급 공강 한도"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class), the idle periods between lessons of a day "
        "beyond max_per_day (None = no daily allowance), plus the idle periods of the week beyond max_per_week (None = no "
        "weekly allowance). One unit of cost is one idle period too many; 0 means every listed class stays within both "
        "allowances."
    )
    description_ko = (
        "classes에 적은 학급(학급 id, 비우면 모든 학급)마다, 하루의 수업 사이 공강이 "
        "max_per_day(None이면 일일 한도 없음)를 넘는 만큼과 한 주의 공강 합이 "
        "max_per_week(None이면 주간 한도 없음)를 넘는 만큼을 더합니다. 넘은 공강 한 교시가 비용 "
        "1이며, 0이면 적은 학급이 두 한도 안에 있습니다."
    )
    kinds = {"classes": "labels", "max_per_day": "whole", "max_per_week": "whole"}
    classes: tuple[str, ...] = ()
    max_per_day: int | None = 0
    max_per_week: int | None = None


@dataclass(frozen=True)
class TeacherLunchBreakCost(EnterpriseConstraint):
    """Enterprise: teaching days without a free period in the lunch window. Default: hard, weight 1."""

    name = "teacher_lunch_break_cost"
    label_en = "Teacher lunch break"
    label_ko = "교사 점심 시간 보장"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher) and each day they teach, 1 when fewer than "
        "min_free of the periods first_period to last_period are free of lessons. One unit of cost is one day without a "
        "lunch break; 0 means every listed teacher has min_free free periods in the window on each of their days."
    )
    description_ko = (
        "teachers에 적은 교사(교사 id, 비우면 모든 교사)마다, 수업이 있는 날에 first_period "
        "교시부터 last_period 교시까지 중 수업 없는 교시가 min_free보다 적으면 1입니다. 점심을 못 "
        "먹는 하루가 비용 1이며, 0이면 적은 교사가 출근하는 날마다 그 시간대에 min_free 교시 이상 비어 "
        "있습니다."
    )
    kinds = {"teachers": "labels", "first_period": "count", "last_period": "count", "min_free": "count"}
    default_level = "hard"
    ordered = (("first_period", "last_period"),)
    teachers: tuple[str, ...] = ()
    first_period: int = 4
    last_period: int = 5
    min_free: int = 1


@dataclass(frozen=True)
class ClassLunchBreakCost(EnterpriseConstraint):
    """Enterprise: school days of a class without a free period in the lunch window. Default: hard, weight 1."""

    name = "class_lunch_break_cost"
    label_en = "Class lunch break"
    label_ko = "학급 점심 시간 보장"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class) and each day it has a lesson, 1 when fewer "
        "than min_free of the periods first_period to last_period are free of lessons. One unit of cost is one day "
        "without a lunch break; 0 means every listed class has min_free free periods in the window on each of its days."
    )
    description_ko = (
        "classes에 적은 학급(학급 id, 비우면 모든 학급)마다, 수업이 있는 날에 first_period "
        "교시부터 last_period 교시까지 중 수업 없는 교시가 min_free보다 적으면 1입니다. 점심 시간이 "
        "없는 하루가 비용 1이며, 0이면 적은 학급이 수업 있는 날마다 그 시간대에 min_free 교시 이상 비어 "
        "있습니다."
    )
    kinds = {"classes": "labels", "first_period": "count", "last_period": "count", "min_free": "count"}
    default_level = "hard"
    ordered = (("first_period", "last_period"),)
    classes: tuple[str, ...] = ()
    first_period: int = 4
    last_period: int = 5
    min_free: int = 1


@dataclass(frozen=True)
class TeacherGapLengthCost(EnterpriseConstraint):
    """Enterprise: idle stretches between a teacher's lessons longer than `max_length`. Default: soft, weight 1."""

    name = "teacher_gap_length_cost"
    label_en = "Teacher long idle stretch"
    label_ko = "교사 연속 공강 길이"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher) and each stretch of idle periods between "
        "two lessons of a day, the periods beyond max_length. One unit of cost is one period; 0 means no listed teacher "
        "waits more than max_length periods in a row between lessons."
    )
    description_ko = (
        "teachers에 적은 교사(교사 id, 비우면 모든 교사)마다, 하루의 두 수업 사이에 이어진 공강이 "
        "max_length를 넘는 만큼을 셉니다. 한 교시가 비용 1이며, 0이면 적은 교사가 수업 사이에 "
        "max_length 교시 넘게 연달아 기다리지 않습니다."
    )
    kinds = {"teachers": "labels", "max_length": "whole"}
    teachers: tuple[str, ...] = ()
    max_length: int = 1


@dataclass(frozen=True)
class TeacherSplitDaysCost(EnterpriseConstraint):
    """Enterprise: free days between a teacher's first and last teaching day of the week. Default: soft, weight 1."""

    name = "teacher_split_days_cost"
    label_en = "Teaching days together"
    label_ko = "교사 출근일 연속"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher), the days without a lesson between their "
        "first and their last teaching day of the week, so that a part-time teacher's days come in a row. One unit of "
        "cost is one such day; 0 means every listed teacher's teaching days are consecutive."
    )
    description_ko = (
        "teachers에 적은 교사(교사 id, 비우면 모든 교사)마다, 한 주의 첫 출근일과 마지막 출근일 사이에 "
        "수업이 없는 날을 셉니다. 시간제 교사의 출근일을 붙여 줍니다. 그런 하루가 비용 1이며, 0이면 적은 교사의 "
        "출근일이 모두 이어져 있습니다."
    )
    kinds = {"teachers": "labels"}
    teachers: tuple[str, ...] = ()


@dataclass(frozen=True)
class TeacherPeriodBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread across teachers of lessons in one period (global). Default: soft, weight 1."""

    name = "teacher_period_balance_cost"
    label_en = "Fair share of one period"
    label_ko = "특정 교시 공평 배분"
    description_en = (
        "The gap, among the listed teachers (teacher ids; empty = every teacher), between the teacher with the most days "
        "teaching in period and the one with the fewest, such as an even share of first periods. One unit of cost is one "
        "day; 0 means every listed teacher teaches in that period on as many days."
    )
    description_ko = (
        "teachers에 적은 교사(교사 id, 비우면 모든 교사) 가운데 period 교시에 수업하는 날이 가장 많은 "
        "교사와 가장 적은 교사의 일수 차이입니다. 1교시 수업을 고르게 나눌 때 씁니다. 하루가 비용 1이며, 0이면 "
        "적은 교사가 그 교시에 같은 일수만큼 수업합니다."
    )
    kinds = {"teachers": "labels", "period": "count"}
    teachers: tuple[str, ...] = ()
    period: int = 1


@dataclass(frozen=True)
class CourseMinDaysBetweenCost(EnterpriseConstraint):
    """Enterprise: two teaching days of a course fewer than `min_days` apart. Default: soft, weight 1."""

    name = "course_min_days_between_cost"
    label_en = "Days between a course's lessons"
    label_ko = "수업 간 최소 간격"
    description_en = (
        "For every course, the pairs of days with a lesson that are fewer than min_days apart (2 = not on consecutive "
        "days); with wrap, the last and the first day of the week count as neighbours. One unit of cost is one such pair "
        "of days; 0 means every course's days are at least min_days apart."
    )
    description_ko = (
        "수업(과목 배정)마다, 수업이 있는 두 날의 간격이 min_days보다 가까운 쌍을 셉니다(2면 이틀 연속 "
        "금지). wrap이면 주의 마지막 날과 첫날도 이웃으로 봅니다. 그런 날짜 쌍 하나가 비용 1이며, 0이면 모든 "
        "수업의 요일이 min_days 이상 떨어져 있습니다."
    )
    kinds = {"min_days": "count", "wrap": "flag"}
    min_days: int = 2
    wrap: bool = False


@dataclass(frozen=True)
class CourseSamePeriodCost(EnterpriseConstraint):
    """Enterprise: lessons of a course away from the period it uses most. Default: soft, weight 1."""

    name = "course_same_period_cost"
    label_en = "Same period every day"
    label_ko = "매일 같은 교시"
    description_en = (
        "For every course, the lessons (block lessons left out) that are not in the period the course uses most often "
        "across the week. One unit of cost is one such lesson; 0 means every course always meets in the same period."
    )
    description_ko = (
        "수업마다, 그 수업이 한 주에 가장 자주 쓰는 교시가 아닌 교시에 놓인 수업(블록 수업 제외)을 셉니다. 그런 "
        "수업 하나가 비용 1이며, 0이면 모든 수업이 늘 같은 교시에 있습니다."
    )


@dataclass(frozen=True)
class CoursePeriodVarietyCost(EnterpriseConstraint):
    """Enterprise: lessons of a course that repeat a period it already uses on another day. Default: soft, weight 1."""

    name = "course_period_variety_cost"
    label_en = "Different periods across days"
    label_ko = "요일마다 다른 교시"
    description_en = (
        "For every course and every period, the days it meets in that period beyond the first (block lessons left out), "
        "so that a subject is not always in the same period. One unit of cost is one repeat; 0 means no course meets in "
        "the same period on two days."
    )
    description_ko = (
        "수업마다 교시마다, 그 교시에 수업하는 날이 하루를 넘는 만큼을 셉니다(블록 수업 제외). 한 과목이 늘 같은 "
        "교시에 오지 않게 합니다. 반복 한 번이 비용 1이며, 0이면 어느 수업도 두 날에 같은 교시를 쓰지 않습니다."
    )


@dataclass(frozen=True)
class UnintendedDoubleCost(EnterpriseConstraint):
    """Enterprise: two lessons of a course back to back that are not a block. Default: soft, weight 1."""

    name = "unintended_double_cost"
    label_en = "Unplanned double periods"
    label_ko = "의도하지 않은 연강"
    description_en = (
        "For every course, the pairs of its lessons in consecutive periods of a day that are not part of a block. One "
        "unit of cost is one such pair; 0 means a course meets twice in a row only where a block asks for it."
    )
    description_ko = (
        "수업마다, 블록이 아닌데 하루의 연달은 두 교시에 놓인 수업 쌍을 셉니다. 그런 쌍 하나가 비용 1이며, 0이면 "
        "블록으로 정한 경우에만 같은 수업이 연달아 옵니다."
    )


@dataclass(frozen=True)
class CoursePairRelationCost(EnterpriseConstraint):
    """Enterprise: listed pairs of courses that break a relation between their lessons. Default: hard, weight 1."""

    name = "course_pair_relation_cost"
    label_en = "Relation between two courses"
    label_ko = "두 수업 사이 관계"
    description_en = (
        "For every listed pair of courses (course ids), the days that break relation: not_overlapping counts the periods "
        "both meet in; same_day the days only one of them meets; different_day the days both meet; adjacent the days both "
        "meet without a lesson of one right next to a lesson of the other; consecutive the days both meet without a "
        "lesson of the second right after one of the first; ordered the days a lesson of the first comes after the first "
        "lesson of the second. A course id the timetable does not hold names nothing. 0 means every pair keeps the "
        "relation."
    )
    description_ko = (
        "pairs에 적은 수업 쌍(수업 id)마다 relation을 어긴 만큼을 셉니다. not_overlapping은 "
        "둘이 함께 놓인 교시 수, same_day는 둘 중 하나만 있는 날, different_day는 둘 다 있는 "
        "날, adjacent는 둘 다 있는데 서로 붙어 있지 않은 날, consecutive는 둘 다 있는데 첫째 바로 "
        "다음 교시에 둘째가 오지 않는 날, ordered는 첫째 수업이 둘째의 첫 수업보다 뒤에 오는 날입니다. 시간표에 "
        "없는 수업 id는 아무것도 가리키지 않습니다. 0이면 모든 쌍이 관계를 지킵니다."
    )
    kinds = {
        "pairs": "label_pairs",
        "relation": ("not_overlapping", "same_day", "different_day", "adjacent", "consecutive", "ordered"),
    }
    default_level = "hard"
    pairs: tuple[tuple[str, str], ...] = ()
    relation: str = "not_overlapping"


@dataclass(frozen=True)
class SubjectDailyLoadCost(EnterpriseConstraint):
    """Enterprise: a class's periods of the listed subjects on a day, beyond a cap or in too long a run. Default: soft, weight 1."""

    name = "subject_daily_load_cost"
    label_en = "Demanding subjects per day"
    label_ko = "집중 과목 일일 부담"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class) and each day, the periods of the listed "
        "subjects (subject ids; empty = every subject) above max_per_day (None = no cap), plus the periods beyond "
        "max_consecutive in each unbroken run of them (None = no cap). One unit of cost is one period; 0 means no class "
        "has more of those subjects on a day, or in a row, than allowed."
    )
    description_ko = (
        "classes에 적은 학급(학급 id, 비우면 모든 학급)마다 날마다, subjects에 적은 과목(과목 id, "
        "비우면 모든 과목)의 교시 수가 max_per_day(None이면 상한 없음)를 넘는 만큼과, 그 과목이 연달아 "
        "이어진 구간마다 max_consecutive(None이면 상한 없음)를 넘는 만큼을 더합니다. 한 교시가 비용 "
        "1이며, 0이면 어느 학급도 그 과목을 하루에, 또는 연달아 허용보다 많이 듣지 않습니다."
    )
    kinds = {"subjects": "labels", "classes": "labels", "max_per_day": "whole", "max_consecutive": "count"}
    subjects: tuple[str, ...] = ()
    classes: tuple[str, ...] = ()
    max_per_day: int | None = 3
    max_consecutive: int | None = None


@dataclass(frozen=True)
class SubjectSuccessionCost(EnterpriseConstraint):
    """Enterprise: a subject that follows another one too closely in a class's day. Default: soft, weight 1."""

    name = "subject_succession_cost"
    label_en = "Subject order within a day"
    label_ko = "과목 순서 간격"
    description_en = (
        "For every class and day, the pairs of a lesson of first_subjects and a later lesson of then_subjects (subject "
        "ids) with fewer than min_gap periods from the one to the other (1 = not in the very next period), such as "
        "mathematics right after physical education. One unit of cost is one such pair; 0 means no listed subject follows "
        "the other that closely. With either list empty the cost is 0."
    )
    description_ko = (
        "학급마다 날마다, first_subjects의 수업 뒤에 then_subjects의 수업(과목 id)이 "
        "min_gap 교시 안에 오는 쌍을 셉니다(1이면 바로 다음 교시 금지). 체육 바로 뒤의 수학 같은 "
        "경우입니다. 그런 쌍 하나가 비용 1이며, 0이면 적은 과목이 그만큼 가까이 이어지지 않습니다. 두 목록 중 "
        "하나가 비면 비용은 0입니다."
    )
    kinds = {"first_subjects": "labels", "then_subjects": "labels", "min_gap": "count"}
    first_subjects: tuple[str, ...] = ()
    then_subjects: tuple[str, ...] = ()
    min_gap: int = 1


@dataclass(frozen=True)
class StandbyTeacherCost(EnterpriseConstraint):
    """Enterprise: periods with too few teachers free to cover a lesson (global). Default: soft, weight 1."""

    name = "standby_teacher_cost"
    label_en = "Teachers free for cover"
    label_ko = "보강 대기 교사"
    description_en = (
        "For every period of the week, how many of the listed teachers (teacher ids; empty = every teacher) without a "
        "lesson then fall short of min_free, so that someone can stand in for an absent colleague. One unit of cost is "
        "one missing free teacher in one period; 0 means min_free listed teachers are free in every period."
    )
    description_ko = (
        "한 주의 교시마다, teachers에 적은 교사(교사 id, 비우면 모든 교사) 가운데 그 교시에 수업이 없는 "
        "교사가 min_free에 모자라는 만큼을 셉니다. 결근한 교사를 대신할 사람을 남겨 둡니다. 한 교시에 모자란 "
        "교사 한 명이 비용 1이며, 0이면 모든 교시에 적은 교사 min_free명이 비어 있습니다."
    )
    kinds = {"teachers": "labels", "min_free": "count"}
    teachers: tuple[str, ...] = ()
    min_free: int = 1


@dataclass(frozen=True)
class ClassTeacherDailyCost(EnterpriseConstraint):
    """Enterprise: school days on which a class has no lesson with its homeroom teacher. Default: soft, weight 1."""

    name = "class_teacher_daily_cost"
    label_en = "Homeroom teacher every day"
    label_ko = "담임 매일 수업"
    description_en = (
        "For every listed pair of a class and a teacher (class id, teacher id), the days the class has lessons but none "
        "with that teacher (several pairs of one class: none with any of them). One unit of cost is one such day; 0 means "
        "every listed class meets its homeroom teacher on each of its days."
    )
    description_ko = (
        "pairs에 적은 학급과 교사의 쌍(학급 id, 교사 id)마다, 학급에 수업은 있는데 그 교사와의 수업이 없는 "
        "날을 셉니다(한 학급에 쌍이 여럿이면 그중 누구와도 없는 날). 그런 하루가 비용 1이며, 0이면 적은 학급이 "
        "수업 있는 날마다 담임을 만납니다."
    )
    kinds = {"pairs": "label_pairs"}
    pairs: tuple[tuple[str, str], ...] = ()


@dataclass(frozen=True)
class BlockAcrossBreakCost(EnterpriseConstraint):
    """Enterprise: block lessons on both sides of a listed break. Default: hard, weight 1."""

    name = "block_across_break_cost"
    label_en = "Blocks not across a break"
    label_ko = "쉬는 시간에 걸친 블록"
    description_en = (
        "For every course and day, the breaks listed in after_periods (a break falls right after each of those periods, "
        "such as lunch after period 4) with a block lesson of the course in the period before and in the period after. "
        "One unit of cost is one block split by a break; 0 means no block runs across a listed break."
    )
    description_ko = (
        "수업마다 날마다, after_periods에 적은 쉬는 시간(적은 교시 바로 뒤, 예: 4교시 뒤 점심)의 앞 "
        "교시와 뒤 교시에 모두 그 수업의 블록 수업이 놓인 경우를 셉니다. 쉬는 시간에 걸친 블록 하나가 비용 1이며, "
        "0이면 어떤 블록도 적은 쉬는 시간을 넘어가지 않습니다."
    )
    kinds = {"after_periods": "indices"}
    default_level = "hard"
    after_periods: tuple[int, ...] = ()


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
