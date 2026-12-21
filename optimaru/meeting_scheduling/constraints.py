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

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.overtime_cost import OvertimeCost
from ._constraints.room_capacity_cost import RoomCapacityCost
from ._constraints.day_crossing_cost import DayCrossingCost
from ._constraints.meeting_end_time_cost import MeetingEndTimeCost
from ._constraints.larger_room_capacity_cost import LargerRoomCapacityCost
from ._constraints.room_conflict_cost import RoomConflictCost
from ._constraints.required_attendance_conflict_cost import RequiredAttendanceConflictCost
from ._constraints.required_and_preferred_attendance_conflict_cost import RequiredAndPreferredAttendanceConflictCost
from ._constraints.preferred_attendance_conflict_cost import PreferredAttendanceConflictCost
from ._constraints.consecutive_meetings_cost import ConsecutiveMeetingsCost
from ._constraints.meeting_overlap_cost import MeetingOverlapCost
from ._constraints.room_change_cost import RoomChangeCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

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
