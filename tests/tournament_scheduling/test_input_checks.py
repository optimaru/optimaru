"""The compiled schedule's indices are checked before they index the (team, day) tables."""

import pytest

import optimaru.tournament_scheduling as ts
from optimaru.tournament_scheduling import Day, Team, TeamAssignment, TournamentSchedule, UnavailabilityPenalty
from optimaru.tournament_scheduling.constraints import get_constraints

from .._settings import step_limited


def schedule(assignments, penalties=(), teams=3, days=3):
    return TournamentSchedule(
        [Team(f"T{t}") for t in range(teams)],
        [Day(d) for d in range(days)],
        [UnavailabilityPenalty(t, d) for t, d in penalties],
        [TeamAssignment(i, day, team=team) for i, (day, team) in enumerate(assignments)],
    )


def test_set_assignment_refuses_a_team_out_of_range():
    s = schedule([(0, -1), (1, -1)])
    for bad in (3, 2_000_000, -2):
        with pytest.raises(ValueError, match="team assignment 1: team .* out of range -1..2"):
            s.set_assignment([0, bad])
    assert s.assignment() == [-1, -1]
    s.set_assignment([2, -1])
    assert s.assignment() == [2, -1]


@pytest.mark.parametrize(
    ("bad", "message"),
    [
        (schedule([(0, 0), (1, 9)]), "team assignment 1: team 9 is out of range -1..2"),
        (schedule([(0, 0), (5, 1)]), "team assignment 1: day 5 is out of range 0..2"),
        (schedule([(0, 0)], penalties=[(4, 0)]), "unavailability penalty 0: team 4 is out of range 0..2"),
        (schedule([(0, 0)], penalties=[(0, -1)]), "unavailability penalty 0: day -1 is out of range 0..2"),
    ],
)
def test_an_index_out_of_range_is_refused_by_every_entry_point(bad, message):
    calls = [
        ts.calculate_score,
        ts.constraint_costs,
        lambda s: ts.solve(s, config=step_limited(ts, 10_000)),
        lambda s: ts.solve(s, config=step_limited(ts, 10_000), constraints=get_constraints()),
        lambda s: ts.recommend_placements(s, 0),
    ]
    for call in calls:
        with pytest.raises(ValueError, match=message):
            call(bad)
