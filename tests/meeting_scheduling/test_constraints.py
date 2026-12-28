"""Hand-calculated raw costs, through constraint_costs()."""

import pytest

import optimaru.meeting_scheduling as ms
from optimaru.meeting_scheduling.constraints import get_constraints, score


def raw_totals(schedule):
    """The raw cost of each constraint, summed over its units."""
    return {name: sum(entry["costs"]) for name, entry in ms.constraint_costs(schedule).items()}


def level_totals(schedule):
    """The raw costs per default level, at the default weights."""
    totals = {"hard": 0.0, "medium": 0.0, "soft": 0.0}
    for entry in ms.constraint_costs(schedule).values():
        totals[entry["level"]] += entry["weight"] * sum(entry["costs"])
    return totals


def make_base(days: int, grains_per_day: int, capacities: list[int]) -> tuple[list, list, list]:
    people = [ms.Person(str(i)) for i in range(4)]
    grains = [
        ms.TimeGrain(
            str(d * grains_per_day + g),
            grain_index=d * grains_per_day + g,
            day_of_year=100 + d,
            starting_minute_of_day=8 * 60 + 15 * g,
        )
        for d in range(days)
        for g in range(grains_per_day)
    ]
    rooms = [ms.Room(f"R{i}", capacity=c) for i, c in enumerate(capacities)]
    return people, grains, rooms


def make_schedule(days, grains_per_day, capacities, meetings_spec):
    """Each meeting is (duration, required, preferred, grain_pos or None, room)."""
    people, grains, rooms = make_base(days, grains_per_day, capacities)
    meetings = []
    assignments = []
    for i, (duration, required, preferred, grain_pos, room) in enumerate(meetings_spec):
        meetings.append(
            ms.Meeting(
                str(i),
                duration_in_grains=duration,
                required_attendees=required,
                preferred_attendees=preferred,
            )
        )
        grain_room = -1 if grain_pos is None else grain_pos * len(rooms) + room
        assignments.append(ms.MeetingAssignment(str(i), i, grain_room=grain_room))
    return ms.MeetingSchedule(people, grains, rooms, meetings, assignments)


def test_room_conflict_cost():
    # 4 grains from 0 and from 2 in one room.
    s = make_schedule(1, 12, [5, 5], [(4, [], [], 0, 0), (4, [], [], 2, 0)])
    raw = raw_totals(s)
    assert raw["room_conflict_cost"] == 2
    assert raw["meeting_overlap_cost"] == 2
    # Back to back.
    s = make_schedule(1, 12, [5, 5], [(4, [], [], 0, 0), (4, [], [], 4, 0)])
    raw = raw_totals(s)
    assert raw["room_conflict_cost"] == 0
    assert raw["consecutive_meetings_cost"] == 1


def test_overtime_cost():
    # Grains 0..3; the meeting ends on index 5.
    s = make_schedule(1, 4, [5], [(4, [], [], 2, 0)])
    assert raw_totals(s)["overtime_cost"] == 5
    s = make_schedule(1, 4, [5], [(4, [], [], 0, 0)])
    assert raw_totals(s)["overtime_cost"] == 0


def test_attendance_conflicts():
    # A shared required attendee, overlap 2.
    s = make_schedule(1, 12, [5, 5], [(4, [0], [], 0, 0), (4, [0], [], 2, 1)])
    assert raw_totals(s)["required_attendance_conflict_cost"] == 2
    # Required in one meeting, preferred in the other, overlap 4.
    s = make_schedule(1, 12, [5, 5], [(4, [0], [], 0, 0), (4, [], [0], 0, 1)])
    assert raw_totals(s)["required_and_preferred_attendance_conflict_cost"] == 4
    # A shared preferred attendee, overlap 4.
    s = make_schedule(1, 12, [5, 5], [(4, [], [0], 0, 0), (4, [], [0], 0, 1)])
    assert raw_totals(s)["preferred_attendance_conflict_cost"] == 4


def test_room_capacity_and_larger_rooms():
    # Two attendees in a room for 1.
    s = make_schedule(1, 12, [1], [(4, [0], [1], 0, 0)])
    assert raw_totals(s)["room_capacity_cost"] == 1
    # A room for 1 next to a room for 2.
    s = make_schedule(1, 12, [1, 2], [(4, [], [], 0, 0)])
    assert raw_totals(s)["larger_room_capacity_cost"] == 1


def test_room_change_cost():
    # A shared attendee in two rooms, gap 0.
    s = make_schedule(1, 16, [5, 5], [(4, [0], [], 0, 0), (4, [0], [], 4, 1)])
    assert raw_totals(s)["room_change_cost"] == 1
    # Gap 4: no room change.
    s = make_schedule(1, 16, [5, 5], [(4, [0], [], 0, 0), (4, [0], [], 8, 1)])
    assert raw_totals(s)["room_change_cost"] == 0


def test_score_mapping():
    # soft = -(medium * 1e6 + raw soft).
    s = make_schedule(1, 12, [5, 5], [(4, [0], [1], 0, 0), (4, [0], [1], 2, 0)])
    levels = level_totals(s)
    total = ms.calculate_score(s)
    assert total.hard == -levels["hard"]
    assert total.soft == -(levels["medium"] * ms.MEDIUM_SCALE + levels["soft"])
    assert levels["medium"] > 0  # medium really got folded
    assert score(ms.constraint_costs(s), get_constraints()) == (total.hard, total.soft)


def test_unassigned_contributes_nothing():
    s = make_schedule(1, 12, [1], [(4, [0, 1, 2], [], None, 0)])
    score = ms.calculate_score(s)
    assert score.hard == 0
    assert score.soft == 0.0


def test_duplicate_assignment_rejected():
    # Two assignments of one meeting.
    people, grains, rooms = make_base(1, 12, [5])
    meetings = [ms.Meeting("0", duration_in_grains=4)]
    assignments = [ms.MeetingAssignment("0", 0), ms.MeetingAssignment("1", 0)]
    s = ms.MeetingSchedule(people, grains, rooms, meetings, assignments)
    with pytest.raises(ValueError):
        ms.calculate_score(s)
