"""Every constraint of `optimaru.meeting_scheduling`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.consecutive_meetings_cost import ConsecutiveMeetingsCost
from ._constraints.day_crossing_cost import DayCrossingCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.larger_room_capacity_cost import LargerRoomCapacityCost
from ._constraints.meeting_end_time_cost import MeetingEndTimeCost
from ._constraints.meeting_overlap_cost import MeetingOverlapCost
from ._constraints.overtime_cost import OvertimeCost
from ._constraints.preferred_attendance_conflict_cost import PreferredAttendanceConflictCost
from ._constraints.required_and_preferred_attendance_conflict_cost import RequiredAndPreferredAttendanceConflictCost
from ._constraints.required_attendance_conflict_cost import RequiredAttendanceConflictCost
from ._constraints.room_capacity_cost import RoomCapacityCost
from ._constraints.room_change_cost import RoomChangeCost
from ._constraints.room_conflict_cost import RoomConflictCost

__all__ = [
    "ConsecutiveMeetingsCost",
    "DayCrossingCost",
    "DisruptionCost",
    "LargerRoomCapacityCost",
    "MeetingEndTimeCost",
    "MeetingOverlapCost",
    "OvertimeCost",
    "PreferredAttendanceConflictCost",
    "RequiredAndPreferredAttendanceConflictCost",
    "RequiredAttendanceConflictCost",
    "RoomCapacityCost",
    "RoomChangeCost",
    "RoomConflictCost",
    "consecutive_meetings_cost",
    "day_crossing_cost",
    "disruption_cost",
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
]

consecutive_meetings_cost = ConsecutiveMeetingsCost()
day_crossing_cost = DayCrossingCost()
disruption_cost = DisruptionCost()
larger_room_capacity_cost = LargerRoomCapacityCost()
meeting_end_time_cost = MeetingEndTimeCost()
meeting_overlap_cost = MeetingOverlapCost()
overtime_cost = OvertimeCost()
preferred_attendance_conflict_cost = PreferredAttendanceConflictCost()
required_and_preferred_attendance_conflict_cost = RequiredAndPreferredAttendanceConflictCost()
required_attendance_conflict_cost = RequiredAttendanceConflictCost()
room_capacity_cost = RoomCapacityCost()
room_change_cost = RoomChangeCost()
room_conflict_cost = RoomConflictCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
