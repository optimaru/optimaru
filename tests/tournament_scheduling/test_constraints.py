"""The hand-computed cases of the C++ tests through the Python bindings.

unfairness = round6(sqrt(sum(load^2) - sum(load)^2 / n)), soft = -(medium unfairness * 1e6 + soft unfairness).
"""

import pytest

from optimaru.tournament_scheduling import (
    MEDIUM_SCALE,
    Day,
    Team,
    TeamAssignment,
    TournamentSchedule,
    UnavailabilityPenalty,
    calculate_score,
    constraint_costs,
    unfairness,
)


def make_schedule(assignments, penalties=(), teams=3, days=3):
    return TournamentSchedule(
        [Team(f"T{t}") for t in range(teams)],
        [Day(d) for d in range(days)],
        [UnavailabilityPenalty(t, d) for t, d in penalties],
        [TeamAssignment(i, day, team=team) for i, (day, team) in enumerate(assignments)],
    )


def test_medium_scale():
    assert MEDIUM_SCALE == 1e6


def test_unfairness_spot_values():
    assert unfairness([]) == 0.0
    assert unfairness([5]) == 0.0
    assert unfairness([3, 2]) == pytest.approx(0.707107, abs=1e-12)  # sqrt(1/2)
    assert unfairness([1, 1, 2]) == pytest.approx(0.816497, abs=1e-12)  # sqrt(2/3)
    assert unfairness([11, 11, 10, 10, 10, 10, 10]) == pytest.approx(1.19523, abs=1e-12)  # sqrt(10/7)


def test_team_conflict_cost():
    # T0 three times on D0 (3 pairs), T1 on D1 and D2 (0): hard -3. Medium: loads {3, 2} -> 0.707107. No
    # meetings.
    schedule = make_schedule([(0, 0), (0, 0), (0, 0), (1, 1), (2, 1)])
    score = calculate_score(schedule)
    assert score.hard == -3
    assert score.soft == pytest.approx(-707107.0, abs=1e-6)


def test_team_unavailability_cost():
    # The facts (T0, D0) and (T1, D1) both count, plus T1 twice on D1 (1 pair).
    schedule = make_schedule(
        [(0, 0), (1, 1), (1, 1), (2, 1)],
        penalties=[(0, 0), (1, 1)],
    )
    score = calculate_score(schedule)
    assert score.hard == -3
    assert score.soft == pytest.approx(-(unfairness([1, 3]) * MEDIUM_SCALE), abs=1e-6)


def test_team_unavailability_cost_miss():
    schedule = make_schedule([(0, 0)], penalties=[(2, 0)])
    score = calculate_score(schedule)
    assert score.hard == 0
    assert score.soft == 0.0


def test_assignment_count_imbalance_cost():
    # Once per team: 0.
    schedule = make_schedule([(0, 0), (1, 1), (2, 2)])
    score = calculate_score(schedule)
    assert score.hard == 0
    assert score.soft == 0.0
    # Only T2 twice: loads {1,1,2} = 0.816497 medium; a single meeting pair, so soft 0.
    schedule = make_schedule([(0, 0), (1, 1), (2, 2), (0, 2)])
    score = calculate_score(schedule)
    assert score.hard == 0
    assert score.soft == pytest.approx(-816497.0, abs=1e-6)


def test_confrontation_count_imbalance_cost():
    # Three teams meet once each on D0: 0.
    schedule = make_schedule([(0, 0), (0, 1), (0, 2)])
    score = calculate_score(schedule)
    assert score.hard == 0
    assert score.soft == 0.0
    # T2 once more: meetings (0,1)=1 (0,2)=2 (1,2)=2 -> 0.816497 soft, loads {1,1,2} -> 0.816497 medium, T2
    # twice that day -> hard -1.
    schedule = make_schedule([(0, 0), (0, 1), (0, 2), (0, 2)])
    score = calculate_score(schedule)
    assert score.hard == -1
    assert score.soft == pytest.approx(-816497.816497, abs=1e-6)


def test_unassigned_contributes_nothing():
    schedule = make_schedule([(0, -1), (0, 1)], penalties=[(0, 0)])
    score = calculate_score(schedule)
    assert score.hard == 0
    assert score.soft == 0.0


@pytest.mark.parametrize(
    ("name", "assignments", "penalties", "expected"),
    [
        # T0 three times on D0: C(3, 2) = 3 pairs.
        ("team_conflict_cost", [(0, 0), (0, 0), (0, 0), (1, 1), (2, 2)], (), [3.0, 0.0, 0.0]),
        ("team_conflict_cost", [(0, 0), (1, 0), (0, 1)], (), [0.0, 0.0, 0.0]),
        # Two facts on (T0, D1), where T0 plays twice: 2, per fact. T1's fact is on D0, it plays D1.
        ("team_unavailability_cost", [(1, 0), (1, 0), (1, 1)], [(0, 1), (0, 1), (1, 0)], [2.0, 0.0, 0.0]),
        ("team_unavailability_cost", [(0, 0), (1, 1)], [(0, 1), (1, 0)], [0.0, 0.0, 0.0]),
        # Loads {2, 1} -> sqrt(1/2); loads {1, 1, 1} -> 0.
        ("assignment_count_imbalance_cost", [(0, 0), (1, 0), (2, 1)], (), [0.707107]),
        ("assignment_count_imbalance_cost", [(0, 0), (1, 1), (2, 2)], (), [0.0]),
        # Meetings (0,1)=1 (0,2)=2 (1,2)=2 -> sqrt(2/3); every pair once -> 0.
        ("confrontation_count_imbalance_cost", [(0, 0), (0, 1), (0, 2), (0, 2)], (), [0.816497]),
        ("confrontation_count_imbalance_cost", [(0, 0), (0, 1), (0, 2)], (), [0.0]),
    ],
)
def test_raw_costs_by_hand(name, assignments, penalties, expected):
    """One positive and one zero case per constraint, before weight and level."""
    costs = constraint_costs(make_schedule(assignments, penalties))[name]["costs"]
    assert costs == pytest.approx(expected, abs=1e-12)
