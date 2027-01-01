"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `ms.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.meeting_scheduling as ms
    from optimaru.meeting_scheduling.constraints import (
        MeetingOverlapCost, RoomConflictCost, get_constraints,
    )

    ms.solve(schedule, constraints=get_constraints())           # the defaults
    ms.solve(schedule, constraints=[                             # picked
        RoomConflictCost(), MeetingOverlapCost(weight=100),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`ms.constraint_info()` reports the defaults. A constraint may take any of the three levels, and its weight is in
units of that level. One medium unit is ``MEDIUM_SCALE`` (1e6) on the engine's soft level. The unit is a (time
grain, room) cell for the five per-meeting constraints; the seven that compare meetings have one total.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The overlap plus
its square beyond eight grains::

    ms.solve(schedule, constraints=[
        *get_constraints(),
        MeetingOverlapCost(weight=1, exponent=2, offset=8),
    ])

``ms.constraint_costs(schedule, picks)`` keys the second pick ``"meeting_overlap_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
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


#: One ready-made default instance each.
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

#: In no default set: it needs a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order: the per-meeting constraints first.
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
    """The cost function as a list of specs: None = the default set; a list replaces it::

        get_constraints([RoomConflictCost(), MeetingOverlapCost(weight=100)])

    An empty list raises ValueError. A constraint listed several times is scored once per pick.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `ms.constraint_costs(schedule)` returns. Fetch it once and rescore it with other weights::

        raw = ms.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [RoomConflictCost(), MeetingOverlapCost(weight=100)])
        score(raw, [MeetingOverlapCost(), MeetingOverlapCost(exponent=2, offset=8)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError. It is the engine-level (hard, soft): medium is folded into soft at 1e6 per unit.
    """
    return score_costs(costs, get_constraints(constraints))
