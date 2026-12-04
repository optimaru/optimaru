"""What the compiled schedule refuses or re-reads: rounds out of range, inputs changed after
a score, and round indices far apart."""

import pytest

import optimaru.sports_league_scheduling as sl
from optimaru.sports_league_scheduling.constraints import get_constraints


def league(round_indices, matches=None):
    teams = [sl.Team(str(t)) for t in range(4)]
    rounds = [sl.Round(index) for index in round_indices]
    distance = [[0 if a == b else 10 * (a + 1) + (b + 1) for b in range(4)] for a in range(4)]
    return sl.LeagueSchedule(teams, rounds, matches or [], distance)


def fixtures(rounds):
    pairs = [(0, 1), (1, 0), (2, 3), (0, 2), (1, 3)]
    return [sl.Match(f"m{i}", home, away, round=r) for i, ((home, away), r) in enumerate(zip(pairs, rounds))]


def test_set_assignment_refuses_a_round_out_of_range():
    schedule = league(range(3), fixtures([-1] * 5))
    for bad in (3, 1_000_000, -2):
        with pytest.raises(ValueError, match="out of range -1..2"):
            schedule.set_assignment([0, 1, 1, 2, bad])
    assert schedule.assignment() == [-1] * 5  # nothing was written


def test_a_round_out_of_range_is_refused_by_every_entry_point():
    schedule = league(range(3), fixtures([0, 1, 1, 2, 7]))
    calls = [
        sl.calculate_score,
        sl.constraint_costs,
        lambda s: sl.solve(s, time_limit_seconds=0.1),
        lambda s: sl.solve(s, time_limit_seconds=0.1, constraints=get_constraints()),
        lambda s: sl.recommend_placements(s, "m0"),
    ]
    for call in calls:
        with pytest.raises(ValueError, match="m4.*out of range"):
            call(schedule)


def test_matches_replaced_after_a_score_are_prepared_again():
    schedule = league(range(3), fixtures([0, 1, 1, 2, 2]))
    sl.calculate_score(schedule)
    expected = sl.calculate_score(league(range(3), fixtures([1, 2, 0, 0, 1])))
    # New Match objects have never been prepared: their pair ids were read as -1.
    schedule.matches = fixtures([1, 2, 0, 0, 1])
    score = sl.calculate_score(schedule)
    assert (score.hard, score.soft) == (expected.hard, expected.soft)
    costs = sl.constraint_costs(schedule)
    assert sum(costs["repeat_match_on_next_day_cost"]["costs"]) == 1


def test_round_indices_far_apart_score_like_their_dense_layout():
    rounds = [0, 1, 1, 2, 3]
    small = league([0, 1, 3, 5], fixtures(rounds))
    dates = league([20261201, 20261202, 20261204, 2_000_000_000], fixtures(rounds))
    expected = sl.calculate_score(small)
    assert expected.hard == -1  # the reversed fixture on the next index
    score = sl.calculate_score(dates)
    assert (score.hard, score.soft) == (expected.hard, expected.soft)
    assert {k: v["costs"] for k, v in sl.constraint_costs(dates).items()} == {
        k: v["costs"] for k, v in sl.constraint_costs(small).items()
    }
    solved = sl.solve(dates, time_limit_seconds=0.2, random_seed=1, full_assert=True)
    assert solved.score.hard == 0
    assert [r.index for r in dates.rounds] == [20261201, 20261202, 20261204, 2_000_000_000]
