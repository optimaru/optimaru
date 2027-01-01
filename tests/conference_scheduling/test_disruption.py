"""Replanning with few changes: `DisruptionCost` and `disruption()`."""

import pytest

import optimaru.conference_scheduling as cs
from optimaru.conference_scheduling.constraints import DisruptionCost, get_constraints
from optimaru.conference_scheduling.models import ConferenceScheduleModel

from .._settings import step_limited


def _problem():
    return ConferenceScheduleModel.from_core(cs.generate_demo_data())


def _without_last_talk():
    problem = _problem()
    last = len(problem.talks) - 1
    assert all(last not in talk.prerequisite_talks for talk in problem.talks)  # talks name prerequisites by index
    problem.talks = problem.talks[:-1]
    return problem


def _unit(model, slot_room):
    rooms = len(model.rooms)
    return (model.timeslots[slot_room // rooms].id, model.rooms[slot_room % rooms].id)


def _moved(plan, earlier):
    slots = {talk.code: talk.slot_room for talk in earlier.talks if talk.slot_room >= 0}
    return sorted(talk.code for talk in plan.talks if talk.code in slots and talk.slot_room != slots[talk.code])


def test_the_report_counts_the_talks_that_left_their_timeslot_and_room():
    reference = cs.solve(_problem(), config=step_limited(cs, 10_000), random_seed=1)
    assert cs.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    # A pinned talk keeps the problem's value.
    free = [talk for talk in changed.talks if not talk.pinned and talk.slot_room >= 0]
    first = free[0]
    second = next(talk for talk in free if talk.slot_room != first.slot_room)
    third = next(talk for talk in free[1:] if talk is not second)
    left = {}
    for talk in (first, second, third):
        left[_unit(reference, talk.slot_room)] = left.get(_unit(reference, talk.slot_room), 0) + 1
    first.slot_room, second.slot_room = second.slot_room, first.slot_room
    third.slot_room = -1  # unscheduled: it left its timeslot and room too
    report = cs.disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 3
    assert report.by_unit == left  # keyed by the (timeslot id, room id) the talks left


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_schedule_of_a_grown_conference(as_dict):
    reference = cs.solve(_without_last_talk(), config=step_limited(cs, 10_000), random_seed=1)
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=10**6)]
    kept = cs.solve(_problem(), config=step_limited(cs, 10_000), random_seed=2, constraints=picks)  # one talk more
    assert _moved(kept, reference) == []
    assert cs.disruption(kept, reference).changed == 0
