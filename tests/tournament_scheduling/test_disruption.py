"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

import optimaru.tournament_scheduling as ts
from optimaru.tournament_scheduling.constraints import DisruptionCost, get_constraints
from optimaru.tournament_scheduling.models import DayModel, TeamAssignmentModel, generate_demo_data

from .._settings import step_limited


def _grown():
    """The demo with one more day of four slots."""
    problem = generate_demo_data()
    day = len(problem.days)
    problem.days.append(DayModel(date_index=day))
    start = max(assignment.id for assignment in problem.team_assignments) + 1
    problem.team_assignments += [TeamAssignmentModel(id=start + k, day=day, index_in_day=k) for k in range(4)]
    return problem


def _moved(plan, earlier):
    teams = {a.id: a.team for a in earlier.team_assignments if a.team is not None}
    return sorted(a.id for a in plan.team_assignments if a.id in teams and a.team != teams[a.id])


@pytest.fixture(scope="module")
def reference():
    return ts.solve(generate_demo_data(), config=step_limited(ts, 10_000), random_seed=1)


def test_the_report_counts_the_slots_that_lost_their_team(reference):
    assert ts.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    free = [a for a in changed.team_assignments if not a.pinned]
    first, second = free[0], free[1]
    lost = [reference.teams[first.team].name, reference.teams[second.team].name]
    first.team = (first.team + 1) % len(changed.teams)
    second.team = None
    report = ts.disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 2
    assert report.by_unit == {name: lost.count(name) for name in lost}


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_teams_of_a_grown_problem(reference, as_dict):
    given = reference.model_dump(mode="json") if as_dict else reference
    # Hard, because a soft weight of 1000 does not outweigh this use case's other costs on a solve from scratch.
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000, level="hard")]
    kept = ts.solve(_grown(), config=step_limited(ts, 10_000), random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert ts.disruption(kept, reference).changed == 0
