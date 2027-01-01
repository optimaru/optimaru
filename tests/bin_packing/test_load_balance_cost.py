"""load_balance_cost: worked out by hand, and its incremental score against a full recompute."""

import pytest

import optimaru.bin_packing as bp
from optimaru.bin_packing.constraints import LoadBalanceCost, get_constraints


def packed(bins):
    """Weights 8, 7, 3 and 2 fit 2 bins of 10, so the even share is 10."""
    items = [bp.Item("A", 8), bp.Item("B", 7), bp.Item("C", 3), bp.Item("D", 2)]
    problem = bp.BinPackingProblem(10, items)
    problem.set_assignment(bins)
    return problem


@pytest.mark.parametrize(
    ("bins", "costs"),
    [
        ([0, 0, 1, 1], [0, 5, 0, 0]),  # the second bin carries 5
        ([0, 1, 2, 2], [2, 3, 5, 0]),  # an empty bin costs nothing
        ([0, 1, 1, 0], [0, 0, 0, 0]),  # both carry 10
    ],
)
def test_the_cost_by_hand(bins, costs):
    assert bp.constraint_costs(packed(bins))["load_balance_cost"]["costs"] == costs


def test_it_counts_once_it_has_a_weight():
    others = [spec for spec in get_constraints() if spec.name != "load_balance_cost"]
    assert bp.calculate_score(packed([0, 0, 1, 1])) == bp.Score(-5, -2)
    assert bp.calculate_score(packed([0, 0, 1, 1]), [*others, LoadBalanceCost(weight=2)]) == bp.Score(-5, -12)


def test_a_solve_keeps_the_score_right():
    others = [spec for spec in get_constraints() if spec.name != "load_balance_cost"]
    config = bp.SolverConfig()
    config.stop.step_limit = 5_000
    picks = [*others, LoadBalanceCost(weight=1)]
    solved = bp.solve(packed([-1, -1, -1, -1]), config=config, constraints=picks, full_assert=True)
    assert solved.score == bp.Score(0, -2)
