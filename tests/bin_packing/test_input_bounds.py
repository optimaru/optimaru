"""Weights that could leave int64 and bins out of range are refused."""

import pytest

from optimaru import bin_packing


def test_weights_that_add_up_past_2_53_are_refused():
    items = [bin_packing.Item("a", 2**62, bin=0), bin_packing.Item("b", 2**62, bin=0)]
    problem = bin_packing.BinPackingProblem(2**62, items)
    with pytest.raises(ValueError, match="item weights add up to more than 2\\^53"):
        bin_packing.calculate_score(problem)
    with pytest.raises(ValueError, match="item weights add up to more than 2\\^53"):
        bin_packing.solve(problem, time_limit_seconds=0.1)


def test_bin_loads_refuses_a_bin_out_of_range():
    problem = bin_packing.BinPackingProblem(10, [bin_packing.Item("a", 3), bin_packing.Item("b", 4)])
    problem.set_assignment([2_000_000_000, 0])  # sized the vector before: ~16 GB
    with pytest.raises(ValueError, match="item 'a' has bin 2000000000, outside -1..1"):
        problem.bin_loads()
    problem.set_assignment([1, 1])
    assert problem.bin_loads() == [0, 7]
