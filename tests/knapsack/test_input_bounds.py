"""Totals that could leave int64 are refused when the problem is prepared."""

import pytest

from optimaru import knapsack


def test_weights_that_add_up_past_2_53_are_refused():
    # Two items of weight 2^62 wrapped the load negative: both selected scored as feasible.
    items = [knapsack.Item("a", 2**62, 1, selected=1), knapsack.Item("b", 2**62, 1, selected=1)]
    problem = knapsack.KnapsackProblem(10, items)
    with pytest.raises(ValueError, match="item weights add up to more than 2\\^53"):
        knapsack.calculate_score(problem)
    with pytest.raises(ValueError, match="item weights add up to more than 2\\^53"):
        knapsack.solve(problem, time_limit_seconds=0.1)


def test_values_and_usages_that_add_up_past_2_53_are_refused():
    items = [knapsack.Item("a", 1, 2**62), knapsack.Item("b", 1, 2**62)]
    with pytest.raises(ValueError, match="item values add up to more than 2\\^53"):
        knapsack.calculate_score(knapsack.KnapsackProblem(10, items))
    items = [knapsack.Item("a", 1, 1, {"r": 2**62}), knapsack.Item("b", 1, 1, {"r": 2**62})]
    problem = knapsack.KnapsackProblem(10, items, [knapsack.Resource("r", 5)])
    with pytest.raises(ValueError, match="usages of resource 'r' add up to more than 2\\^53"):
        knapsack.calculate_score(problem)


def test_totals_of_exactly_2_53_are_accepted():
    items = [knapsack.Item("a", 2**52, 2**52, selected=1), knapsack.Item("b", 2**52, 2**52, selected=1)]
    score = knapsack.calculate_score(knapsack.KnapsackProblem(2**53, items))
    assert (score.hard, score.soft) == (0, float(2**53))
