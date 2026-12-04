"""Timeslots that end before they start, positions out of range and fields assigned after a score."""

import pytest

import optimaru.conference_scheduling as cs
from optimaru.conference_scheduling.models import ConferenceScheduleModel, RoomModel, TimeslotModel


def conference(start=540, end=600, **talk) -> cs.ConferenceSchedule:
    return cs.ConferenceSchedule(
        name="test",
        talk_types=["B"],
        timeslots=[cs.Timeslot(id="s0", start_minute=start, end_minute=end, talk_types=[0])],
        rooms=[cs.Room("r0", capacity=100, talk_types=[0])],
        speakers=[cs.Speaker("k0")],
        talks=[cs.Talk(code="A", **{"speakers": [0], "slot_room": 0, **talk})],
    )


def test_a_timeslot_ending_before_it_starts_is_refused():
    with pytest.raises(ValueError, match="timeslot 's0': end_minute 540 is before start_minute"):
        TimeslotModel(id="s0", start_minute=600, end_minute=540, talk_types=[0])
    ConferenceScheduleModel(  # an empty timeslot is no error
        name="t",
        talk_types=["B"],
        timeslots=[TimeslotModel(id="s0", start_minute=600, end_minute=600, talk_types=[0])],
        rooms=[RoomModel(id="r0")],
    )
    # On the engine object too: its negative duration would turn penalties into rewards.
    reversed_slot = conference(600, 540)
    for call in (cs.calculate_score, cs.constraint_costs, cs.prepare, lambda c: cs.solve(c, time_limit_seconds=0.05)):
        with pytest.raises(ValueError, match="timeslot s0: end is before start"):
            call(reversed_slot)


@pytest.mark.parametrize(
    ("talk", "message"),
    [
        ({"talk_type": 5}, "talk A: talk type index out of range"),
        ({"talk_type": -1}, "talk A: talk type index out of range"),
        ({"speakers": [0, 7]}, "talk A: speaker index out of range"),
        ({"slot_room": 1}, "talk A: slotRoom out of range"),
        ({"slot_room": -2}, "talk A: slotRoom out of range"),
    ],
)
def test_an_engine_object_with_a_position_out_of_range_is_refused(talk, message):
    for call in (cs.calculate_score, cs.constraint_costs, lambda c: cs.solve(c, time_limit_seconds=0.05)):
        with pytest.raises(ValueError, match=message):
            call(conference(**talk))


def test_set_assignment_checks_the_range():
    schedule = conference()
    with pytest.raises(ValueError, match="slot_room out of range"):
        schedule.set_assignment([1])
    with pytest.raises(ValueError, match="slot_room out of range"):
        schedule.set_assignment([-2])
    schedule.set_assignment([-1])
    assert schedule.assignment() == [-1]


def test_a_field_assigned_after_a_score_is_prepared_again():
    schedule = conference()
    schedule.talks = [cs.Talk(code=code, speakers=[0], slot_room=0) for code in "AB"]
    first = cs.calculate_score(schedule)
    assert schedule.prepared
    # Twice as long a timeslot: twice the overlap of the two talks.
    schedule.timeslots = [cs.Timeslot(id="s0", start_minute=540, end_minute=660, talk_types=[0])]
    assert cs.calculate_score(schedule).hard == 2 * first.hard
    # More talks than the tables of the first score held.
    schedule.talks = [cs.Talk(code=f"T{i}", speakers=[0], slot_room=0) for i in range(50)]
    fresh = conference(540, 660)
    fresh.talks = schedule.talks
    assert cs.calculate_score(schedule).hard == cs.calculate_score(fresh).hard < first.hard
    # A talk that no longer fits the speakers is caught, not read out of range.
    schedule.speakers = []
    with pytest.raises(ValueError, match="speaker index out of range"):
        cs.calculate_score(schedule)
