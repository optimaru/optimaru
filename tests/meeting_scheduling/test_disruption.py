"""Replanning with few changes: `DisruptionCost` and `disruption()`."""

import pytest

import optimaru.meeting_scheduling as ms
from optimaru.meeting_scheduling.constraints import DisruptionCost, get_constraints
from optimaru.meeting_scheduling.models import MeetingAssignmentModel, MeetingModel, generate_demo_data

from .._settings import step_limited


def _grown():
    """The demo with one more short meeting, which is new and never counts."""
    problem = generate_demo_data()
    problem.meetings.append(MeetingModel(id="new-meeting", duration_in_grains=2, required_attendees=[0]))
    problem.meeting_assignments.append(MeetingAssignmentModel(id="new-assignment", meeting=len(problem.meetings) - 1))
    return problem


def _moved(plan, earlier):
    cells = {a.id: a.grain_room for a in earlier.meeting_assignments}
    now = {a.id: a.grain_room for a in plan.meeting_assignments}
    return sorted(key for key, cell in cells.items() if cell is not None and now.get(key) != cell)


def test_the_report_counts_the_meetings_that_moved_cell():
    reference = ms.solve(generate_demo_data(), config=step_limited(ms, 10_000), random_seed=1)
    assert ms.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    first, second = changed.meeting_assignments[0], changed.meeting_assignments[1]
    rooms = len(changed.rooms)
    left = (changed.time_grains[first.grain_room // rooms].id, changed.rooms[first.grain_room % rooms].id)
    first.grain_room = None  # unassigned: counts
    second.grain_room = second.grain_room + 1 if second.grain_room % rooms < rooms - 1 else second.grain_room - 1
    report = ms.disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 2
    assert report.by_unit[left] >= 1
    assert sum(report.by_unit.values()) == 2


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_cells_of_a_grown_problem(as_dict):
    reference = ms.solve(generate_demo_data(), config=step_limited(ms, 10_000), random_seed=1)
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = ms.solve(_grown(), config=step_limited(ms, 10_000), random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert ms.disruption(kept, reference).changed == 0
