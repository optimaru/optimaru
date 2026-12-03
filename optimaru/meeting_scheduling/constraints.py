"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`ms.solve(schedule)`) enables all twelve constraints at the provider weights.
This module is the alternative path next to it: pick constraints, change weights, change
levels, shape the cost, and pass the list to `solve(schedule, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.meeting_scheduling as ms
    from optimaru.meeting_scheduling.constraints import (
        MeetingOverlapCost, RoomConflictCost, get_constraints,
    )

    ms.solve(schedule, constraints=get_constraints())           # the defaults as-is
    ms.solve(schedule, constraints=[                             # picked
        RoomConflictCost(), MeetingOverlapCost(weight=100),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``room_conflict_cost``
is ``RoomConflictCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost, in units of its level.
               ``None`` = the C++ component default (``ms.constraint_info()``
               lists them).
- ``level``    ``None`` = the default level, otherwise a ``Level`` or its name
               (``Level.MEDIUM`` or ``"medium"``). Any flippable constraint may
               take any of the three levels.
               The two attendance conflicts that are not both-required
               (`required_and_preferred_attendance_conflict_cost`,
               `preferred_attendance_conflict_cost`) are **medium**: folded into
               the engine's soft level as ``medium * 1e6`` (``MEDIUM_SCALE``).
               On another level, ``level="hard"`` charges one hard
               unit per person-grain, ``level="soft"`` one soft unit per
               person-grain, and a ``weight`` is in units of the level in effect.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| **
               exponent``, per (grain, room) cell for the five per-meeting
               constraints and on the total for the seven pair constraints.
               2.0 = squared, so concentrated violations grow much costlier.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``sign(c) * max(0, |c| - offset) ** exponent``; ``False``
               shapes ``c - offset`` as it is, so every cell (or total) below the
               offset — an empty cell (cost 0) included — lowers the penalty.
               With an offset it is refused on hard (``OvertimeCost`` and the
               other hard constraints by default), because hard 0 must mean no
               violation; medium folds into soft here, so it is allowed there.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. The overlap plus its square beyond eight grains::

    ms.solve(schedule, constraints=[
        *get_constraints(),
        MeetingOverlapCost(weight=1, exponent=2, offset=8),
    ])

``ms.constraint_costs(schedule, picks)`` keys the second pick
``"meeting_overlap_cost#2"``.

Attendance conflicts split into three terms: hard when both are **required**, medium
when only one is required or both are preferred — levels separate impossible schedules
from merely regrettable ones.

Names (`name`) are the C++ component names in snake_case
(``RoomConflictCost`` -> ``room_conflict_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`ms.list_constraints()`. Module-level instance names use the same snake_case,
so they match the strings `list_constraints()` prints.
"""

from .._constraint import Constraint, Disruption, Level, Score, score_costs, select

__all__ = [
    "ConsecutiveMeetingsCost",
    "Constraint",
    "DayCrossingCost",
    "DisruptionCost",
    "LargerRoomCapacityCost",
    "Level",
    "MeetingEndTimeCost",
    "MeetingOverlapCost",
    "OvertimeCost",
    "PreferredAttendanceConflictCost",
    "RequiredAndPreferredAttendanceConflictCost",
    "RequiredAttendanceConflictCost",
    "RoomCapacityCost",
    "RoomChangeCost",
    "RoomConflictCost",
    "Score",
    "consecutive_meetings_cost",
    "day_crossing_cost",
    "disruption_cost",
    "get_constraints",
    "larger_room_capacity_cost",
    "meeting_end_time_cost",
    "meeting_overlap_cost",
    "overtime_cost",
    "preferred_attendance_conflict_cost",
    "required_and_preferred_attendance_conflict_cost",
    "required_attendance_conflict_cost",
    "room_capacity_cost",
    "room_change_cost",
    "room_conflict_cost",
    "score",
]


class OvertimeCost(Constraint):
    """Meetings ending past the end of the calendar. Default: hard, weight 1.

    The case where no TimeGrain exists at the last grain index. The raw cost is
    that index, not the overrun, so
    running further over costs more."""

    name = "overtime_cost"
    label_en = "Overtime"
    label_ko = "달력 범위 초과"
    description_en = (
        "Meetings that run past the end of the calendar (no time grain exists at their last grain index). "
        "Such a meeting costs its last grain index, not the length of the overrun, so running further over "
        "costs more; 0 means every meeting ends on an existing time grain."
    )
    description_ko = (
        "달력 끝을 넘겨 끝나는 회의(마지막 그레인 인덱스에 해당하는 시간 그레인이 없는 회의)마다 마지막 "
        "그레인 인덱스를 비용으로 더합니다. 비용은 넘친 길이가 아니라 마지막 그레인 인덱스이므로 더 멀리 "
        "넘어갈수록 비용이 커집니다. 0이면 모든 회의가 실제로 존재하는 시간 그레인에서 끝납니다."
    )


class RoomCapacityCost(Constraint):
    """Seats missing in the assigned room for the attendees. Default: hard, weight 1."""

    name = "room_capacity_cost"
    label_en = "Room capacity"
    label_ko = "회의실 수용 인원"
    description_en = (
        "Seats a room is short for the meeting placed in it: required plus preferred attendees minus the "
        "room's capacity, summed over meetings. One unit of cost is one missing seat; 0 means every meeting "
        "fits its room."
    )
    description_ko = (
        "회의마다 필수·선호 참석자 수가 배정된 회의실의 수용 인원을 넘는 만큼을 모두 더합니다. "
        "모자란 좌석 1개가 비용 1이며, 0이면 모든 회의가 배정된 회의실에 수용됩니다."
    )


class DayCrossingCost(Constraint):
    """Meetings whose last grain falls on a different day than the first. Default: hard, weight 1.

    Counted per TimeGrain at the last index on another day. Running off the calendar entirely gives 0 — `overtime_cost`
    values that."""

    name = "day_crossing_cost"
    label_en = "Day crossing"
    label_ko = "날짜 넘김"
    description_en = (
        "Meetings whose last time grain falls on a different day than their first. One unit of cost is one "
        "time grain at the meeting's last grain index on another day (normally one per crossing meeting); "
        "0 means every meeting starts and ends on the same day. A meeting that runs off the calendar costs 0 "
        "here; `overtime_cost` prices it."
    )
    description_ko = (
        "시작한 날과 다른 날에 마지막 시간 그레인이 놓이는 회의를 셉니다. 회의의 마지막 그레인 인덱스에 있는 "
        "시간 그레인 가운데 시작일과 다른 날의 그레인 하나가 비용 1이며(보통 날을 넘는 회의 하나당 1), 0이면 "
        "모든 회의가 같은 날 시작하고 끝납니다. 달력 밖으로 넘어가는 회의는 여기서 비용이 0이며, 그 비용은 "
        "`overtime_cost`가 매깁니다."
    )


class MeetingEndTimeCost(Constraint):
    """Each meeting's own last grain index. Default: soft, weight 1.

    Pulls the whole schedule toward the front of the calendar."""

    name = "meeting_end_time_cost"
    label_en = "Meeting end time"
    label_ko = "회의 종료 시점"
    description_en = (
        "The last grain index of every meeting, summed, which pulls the schedule toward the front of the "
        "calendar. One unit of cost is one grain index; 0 only when every meeting ends on grain 0."
    )
    description_ko = (
        "모든 회의의 마지막 그레인 인덱스를 더해 일정을 달력 앞쪽으로 당깁니다. "
        "그레인 인덱스 1이 비용 1이며, 모든 회의가 0번 그레인에서 끝날 때만 0입니다."
    )


class LargerRoomCapacityCost(Constraint):
    """For every room strictly larger than the assigned one, the capacity difference. Default: soft, weight 1.

    Fills big rooms first and leaves small rooms for meetings that only fit there.
    Per-room totals are precomputed by `ScoreCalculator::prepare`. Not a capacity
    overflow (that is `room_capacity_cost`)."""

    name = "larger_room_capacity_cost"
    label_en = "Larger rooms left free"
    label_ko = "더 큰 회의실의 남는 좌석"
    description_en = (
        "For each meeting, the capacity of every strictly larger room minus the capacity of its own room, "
        "summed, so the big rooms fill first and the small ones stay free for meetings that only fit there. "
        "One unit of cost is one seat; 0 means the meeting sits in a largest room. This is not a capacity "
        "overflow (see `room_capacity_cost`)."
    )
    description_ko = (
        "회의마다 배정된 회의실보다 큰 회의실 각각과의 수용 인원 차이를 더해, 큰 회의실부터 채우고 작은 "
        "회의실은 그곳에만 맞는 회의를 위해 남겨 둡니다. 좌석 1개가 비용 1이며, 0이면 회의가 가장 큰 "
        "회의실에 있습니다. 수용 인원 초과와는 다른 제약입니다(`room_capacity_cost` 참고)."
    )


class RoomConflictCost(Constraint):
    """Grains in which two meetings use the same room at the same time. Default: hard, weight 1."""

    name = "room_conflict_cost"
    label_en = "Room conflict"
    label_ko = "회의실 중복 예약"
    description_en = (
        "Two meetings using the same room at the same time: the time grains each such pair overlaps, summed "
        "over the pairs. One unit of cost is one overlapping grain; 0 means no room is double-booked."
    )
    description_ko = (
        "같은 회의실을 같은 시간에 쓰는 두 회의가 겹치는 시간 그레인을 쌍마다 더합니다. "
        "겹치는 그레인 1개가 비용 1이며, 0이면 중복 예약된 회의실이 없습니다."
    )


class RequiredAttendanceConflictCost(Constraint):
    """Overlapping grains of a person **required in both** meetings. Default: hard, weight 1.

    Someone who must be in two meetings at once makes the schedule impossible, so it
    is hard. A meeting listing the same person as required twice folds in here too."""

    name = "required_attendance_conflict_cost"
    label_en = "Required attendance conflict"
    label_ko = "필수 참석자 일정 충돌"
    description_en = (
        "A person required at two meetings that overlap: overlapping grains times the shared required "
        "attendees, summed over meeting pairs. One unit of cost is one person-grain; 0 means no required "
        "attendee is double-booked."
    )
    description_ko = (
        "겹치는 두 회의에 모두 필수로 참석해야 하는 사람에 대해, 겹치는 그레인 수와 공통 필수 참석자 수의 "
        "곱을 회의 쌍마다 더합니다. 참석자 1명의 1그레인 겹침이 비용 1이며, 0이면 일정이 겹친 필수 참석자가 "
        "없습니다."
    )


class RequiredAndPreferredAttendanceConflictCost(Constraint):
    """Overlapping grains of a person required in one and preferred in the other. Default: medium, weight 1.

    Both directions count — which is why an edge carries separate forward/backward
    weights and the component adds them. The weight is in medium units; the domain
    folds the medium level into the engine soft level as `medium * 1e6`."""

    name = "required_and_preferred_attendance_conflict_cost"
    label_en = "Required and preferred attendance conflict"
    label_ko = "필수·선호 참석자 일정 충돌"
    description_en = (
        "A person required at one meeting and preferred at another that overlaps it, on the medium level: "
        "overlapping grains times such attendees, in both directions, summed over meeting pairs. One unit "
        "of cost is one person-grain; 0 means no such clash."
    )
    description_ko = (
        "한 회의에는 필수로, 겹치는 다른 회의에는 선호로 참석하는 사람에 대해 겹치는 그레인 수와 그런 참석자 "
        "수의 곱을 양방향으로 회의 쌍마다 더하며, 미디엄 수준에서 매깁니다. 참석자 1명의 1그레인 겹침이 "
        "비용 1이며, 0이면 이런 충돌이 없습니다."
    )


class PreferredAttendanceConflictCost(Constraint):
    """Overlapping grains of a person **preferred in both**. Default: medium, weight 1.

    Regrettable rather than impossible, so it sits at medium: below the hard constraints
    and above every soft convenience term. The weight is in medium units; the domain
    folds the medium level into the engine soft level as `medium * 1e6`."""

    name = "preferred_attendance_conflict_cost"
    label_en = "Preferred attendance conflict"
    label_ko = "선호 참석자 일정 충돌"
    description_en = (
        "A person who would prefer to attend two meetings that overlap, on the medium level: overlapping "
        "grains times the shared preferred attendees, summed over meeting pairs. One unit of cost is one "
        "person-grain; 0 means no such clash."
    )
    description_ko = (
        "겹치는 두 회의에 모두 선호로 참석하는 사람에 대해 겹치는 그레인 수와 공통 선호 참석자 수의 곱을 "
        "회의 쌍마다 더하며, 미디엄 수준에서 매깁니다. 참석자 1명의 1그레인 겹침이 비용 1이며, 0이면 이런 "
        "충돌이 없습니다."
    )


class ConsecutiveMeetingsCost(Constraint):
    """Two meetings back to back without a single grain between. Default: soft, weight 100.

    The most expensive soft term of the provider — a day packed with gapless meetings
    is what attendees actually complain about. Any two adjacent meetings count,
    whatever their rooms and attendees."""

    name = "consecutive_meetings_cost"
    label_en = "Back-to-back meetings"
    label_ko = "쉬는 시간 없는 연속 회의"
    description_en = (
        "Pairs of meetings scheduled back to back (one ends at the grain the other starts), whatever their "
        "rooms and attendees. One unit of cost is one such pair; 0 means every meeting is followed by a break."
    )
    description_ko = (
        "회의실이나 참석자와 관계없이, 한 회의가 끝나는 그레인에 다른 회의가 바로 시작하는 회의 쌍을 셉니다. "
        "해당 쌍마다 비용 1을 더하며, 0이면 모든 회의 사이에 쉬는 시간이 있습니다."
    )


class MeetingOverlapCost(Constraint):
    """Grains in which any two meetings run at once. Default: soft, weight 10.

    Regardless of room or attendees. Spreads the calendar so meetings someone might
    want to attend both of do not overlap."""

    name = "meeting_overlap_cost"
    label_en = "Meeting overlap"
    label_ko = "회의 시간 겹침"
    description_en = (
        "Time grains during which any two meetings run at once, regardless of room or attendees, summed "
        "over the pairs. One unit of cost is one overlapping grain; 0 means no two meetings overlap."
    )
    description_ko = (
        "회의실이나 참석자와 관계없이 두 회의가 동시에 진행되는 시간 그레인을 쌍마다 더합니다. "
        "겹치는 그레인 1개가 비용 1이며, 0이면 시간이 겹치는 회의가 없습니다."
    )


class RoomChangeCost(Constraint):
    """Shared attendees whose next meeting starts within two grains in a different room. Default: soft, weight 1.

    Unlike the three conflict constraints, this is not about overlap — it fires
    precisely when meetings do **not** overlap much (people have to pack up and walk)."""

    name = "room_change_cost"
    label_en = "Room change"
    label_ko = "회의실 이동"
    description_en = (
        "Attendees who have to switch rooms between close meetings: for every pair of meetings sharing "
        "attendees where the later one starts in a different room no more than two grains after the earlier "
        "one ends, the number of shared attendances. One unit of cost is one attendee's room switch; 0 means "
        "nobody changes rooms between close meetings."
    )
    description_ko = (
        "같은 참석자가 있는 두 회의에서 나중 회의가 앞 회의가 끝난 뒤 2그레인 안에 다른 회의실에서 시작하면, "
        "두 회의에 공통으로 참석하는 인원수만큼 비용을 더합니다. 참석자 한 명의 회의실 이동이 비용 1이며, "
        "0이면 가까운 회의 사이에 회의실을 옮기는 사람이 없습니다."
    )


class DisruptionCost(Disruption):
    """Meetings in another (time grain, room) than in a reference plan (minimal-disruption replanning).
    Default: soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `MeetingScheduleModel` (or its dict),
    matched by meeting assignment id (its time grains and rooms in the same order, as
    `with_initial_solution` requires); per (starting time grain, room) cell, the meetings that started there
    in the reference and now start elsewhere or are unassigned. A meeting moved by one grain in the same
    room counts too."""

    description_en = (
        "Meetings given another starting time grain or another room than in the reference plan, or left "
        "unassigned, counted at the (time grain, room) they left. Meetings the reference leaves unassigned never "
        "count; 0 means every meeting keeps its reference time and room."
    )
    description_ko = (
        "기준 계획과 다른 시작 시간 그레인이나 다른 회의실로 배정되었거나 미배정으로 남은 회의의 수로, "
        "회의가 떠난 (시간 그레인, 회의실)에서 셉니다. 기준 계획에서 미배정이던 회의는 세지 않으며, "
        "0이면 모든 회의가 기준 계획의 시간과 회의실을 그대로 유지합니다."
    )


#: Ready-made default instances (``room_conflict_cost`` is ``RoomConflictCost()``).
overtime_cost = OvertimeCost()
room_capacity_cost = RoomCapacityCost()
day_crossing_cost = DayCrossingCost()
meeting_end_time_cost = MeetingEndTimeCost()
larger_room_capacity_cost = LargerRoomCapacityCost()
room_conflict_cost = RoomConflictCost()
required_attendance_conflict_cost = RequiredAttendanceConflictCost()
required_and_preferred_attendance_conflict_cost = RequiredAndPreferredAttendanceConflictCost()
preferred_attendance_conflict_cost = PreferredAttendanceConflictCost()
consecutive_meetings_cost = ConsecutiveMeetingsCost()
meeting_overlap_cost = MeetingOverlapCost()
room_change_cost = RoomChangeCost()
#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order (unit constraints first, globals after).
_DEFAULTS = (
    overtime_cost,
    room_capacity_cost,
    day_crossing_cost,
    meeting_end_time_cost,
    larger_room_capacity_cost,
    room_conflict_cost,
    required_attendance_conflict_cost,
    required_and_preferred_attendance_conflict_cost,
    preferred_attendance_conflict_cost,
    consecutive_meetings_cost,
    meeting_overlap_cost,
    room_change_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all twelve default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([RoomConflictCost(), MeetingOverlapCost(weight=100)])

    Same contract as the C++ applyConstraints: an empty list is an error (pass
    None for the defaults); a constraint named several times is scored once per
    pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `ms.constraint_costs(schedule)` returns: per constraint, the
    **raw** cost of each unit (before weight, exponent, offset and level rounding).
    Fetch it once and rescore with different weights without re-solving::

        raw = ms.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [RoomConflictCost(), MeetingOverlapCost(weight=100)])
        score(raw, [MeetingOverlapCost(), MeetingOverlapCost(exponent=2, offset=8)])

    No solver and no search are involved. The arithmetic matches the engine —
    each unit contributes ``weight * shape(cost, exponent, offset, clip)`` and hard
    contributions are **rounded per unit** before summing (the same order as the
    engine's applyRaw; rounding the total afterwards gives different values). A
    second pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.

    The returned value is the **engine-level** (hard, soft) — the same as
    `schedule.score`: the medium level (the two non-required attendance
    conflicts) is folded into soft as ``medium * 1e6``, the ``medium_fold``
    every entry of ``costs`` carries.
    """
    return score_costs(costs, get_constraints(constraints))
