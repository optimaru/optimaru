"""Negative grain indices and fields assigned after a score."""

import pytest

import optimaru.meeting_scheduling as ms
from optimaru.meeting_scheduling.models import TimeGrainModel


def schedule(first_index: int = 0, grains: int = 4, duration: int = 2) -> ms.MeetingSchedule:
    return ms.MeetingSchedule(
        [ms.Person("p0")],
        [ms.TimeGrain(f"g{i}", first_index + i, 1, 480 + 15 * i) for i in range(grains)],
        [ms.Room("r0", capacity=5)],
        [ms.Meeting("m0", duration_in_grains=duration, required_attendees=[0])],
        [ms.MeetingAssignment("a0", 0)],
    )


def test_a_negative_grain_index_is_refused():
    """overtime_cost charges the last grain index of a meeting that runs past the calendar: with
    negative indices that was free (index 0) or a reward that lifted the hard score above 0."""
    with pytest.raises(ValueError, match="greater than or equal to 0"):
        TimeGrainModel(id="g", grain_index=-1, day_of_year=1, starting_minute_of_day=480)
    TimeGrainModel(id="g", grain_index=0, day_of_year=1, starting_minute_of_day=480)
    negative = schedule(first_index=-6)
    for call in (ms.calculate_score, ms.constraint_costs, lambda s: ms.solve(s, time_limit_seconds=0.05)):
        with pytest.raises(ValueError, match="time grain g0: grainIndex must be >= 0"):
            call(negative)


def test_overtime_is_a_penalty_from_index_zero():
    late = schedule(first_index=0)
    late.set_assignment([late.grain_room_of(3, 0)])  # grains 3 and 4: index 4 does not exist
    assert sum(ms.constraint_costs(late)["overtime_cost"]["costs"]) == 4.0
    assert ms.calculate_score(late).hard == -4


def test_a_field_assigned_after_a_score_is_prepared_again():
    late = schedule()
    late.set_assignment([late.grain_room_of(3, 0)])
    assert ms.calculate_score(late).hard == -4
    late.time_grains = [ms.TimeGrain(f"g{i}", i, 1, 480 + 15 * i) for i in range(5)]
    assert ms.calculate_score(late).hard == 0
    late.meetings = [ms.Meeting("m0", duration_in_grains=4, required_attendees=[0])]
    assert ms.calculate_score(late).hard == -6  # grains 3..6, the last one missing
