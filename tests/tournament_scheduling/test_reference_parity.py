"""The engine against `reference_tournament_scheduling`, an independent Python scorer, on random schedules."""

import random

import pytest

import optimaru.tournament_scheduling as ts

from .._reference import check_reference
from . import reference_tournament_scheduling as ref

REFERENCED = ref.constraint_costs([], [])


@pytest.mark.parametrize("row", ts.constraint_info(), ids=lambda row: row.name)
def test_a_constraint_has_a_reference(row):
    check_reference(row, REFERENCED)


@pytest.mark.parametrize("seed", range(40))
def test_random_schedules_match_the_reference(seed):
    """With repeated facts, teams twice on a day and slots without a team."""
    rng = random.Random(seed)
    teams, days = rng.randint(1, 6), rng.randint(1, 6)
    slots = [
        (rng.randrange(days), None if rng.random() < 0.1 else rng.randrange(teams)) for _ in range(rng.randint(0, 20))
    ]
    penalties = [(rng.randrange(teams), rng.randrange(days)) for _ in range(rng.randint(0, 8))]
    schedule = ts.TournamentSchedule(
        [ts.Team(f"T{t}") for t in range(teams)],
        [ts.Day(d) for d in range(days)],
        [ts.UnavailabilityPenalty(team, day) for team, day in penalties],
        [ts.TeamAssignment(i, day, team=-1 if team is None else team) for i, (day, team) in enumerate(slots)],
    )
    expected = ref.constraint_costs(slots, penalties)
    raw = ts.constraint_costs(schedule)
    assert {name: sum(raw[name]["costs"]) for name in expected} == pytest.approx(expected, abs=1e-12)
    score = ts.calculate_score(schedule)
    hard = expected["team_conflict_cost"] + expected["team_unavailability_cost"]
    soft = (
        expected["assignment_count_imbalance_cost"] * ts.MEDIUM_SCALE + expected["confrontation_count_imbalance_cost"]
    )
    assert (score.hard, score.soft) == (-hard, pytest.approx(-soft, abs=1e-6))
