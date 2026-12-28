"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

import optimaru.bin_packing as bp
from optimaru.bin_packing import disruption, solve
from optimaru.bin_packing.constraints import DisruptionCost, get_constraints
from optimaru.bin_packing.models import BinPackingProblemModel


def _problem(*extra) -> BinPackingProblemModel:
    items = [{"id": name, "weight": weight} for name, weight in zip("ABCDEF", (6, 5, 4, 4, 3, 2), strict=True)]
    return BinPackingProblemModel(bin_capacity=10, items=[*items, *extra])


def _moved(plan, earlier):
    bins = {item.id: item.bin for item in earlier.items}
    return sorted(item.id for item in plan.items if item.id in bins and item.bin != bins[item.id])


def test_the_report_counts_the_items_that_left_their_bin():
    reference = solve(_problem(), time_limit_seconds=0.2, random_seed=1)
    assert disruption(reference, reference) == (0, {}, None)
    swapped = reference.model_copy(deep=True)
    first, second = swapped.items[0], swapped.items[1]
    first.bin, second.bin = second.bin, first.bin
    report = disruption(swapped, reference)
    assert report.changed == len(_moved(swapped, reference)) == (2 if first.bin != second.bin else 0)
    assert sum(report.by_unit.values()) == report.changed


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_bins_of_a_grown_problem(as_dict):
    reference = solve(_problem(), time_limit_seconds=0.2, random_seed=1)
    grown = _problem({"id": "G", "weight": 3})  # a new item: it never counts
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = solve(grown, time_limit_seconds=0.3, random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert disruption(kept, reference).changed == 0


def test_a_new_item_at_the_front_does_not_renumber_the_reference_bins():
    """The renumbering after a search follows the order of the items, so it must not run here."""
    weights = [10 + 7 * i % 51 for i in range(30)]
    earlier = bp.BinPackingProblem(bin_capacity=100, items=[bp.Item(f"i{i}", w) for i, w in enumerate(weights)])
    reference = solve(earlier, time_limit_seconds=0.2, random_seed=1).assignment()
    grown = bp.BinPackingProblem(
        bin_capacity=100, items=[bp.Item("new", 40), *(bp.Item(f"i{i}", w) for i, w in enumerate(weights))]
    )
    picks = [*get_constraints(), DisruptionCost(reference=[-1, *reference], weight=1000)]
    solve(grown, time_limit_seconds=0.5, random_seed=1, constraints=picks)
    assert grown.assignment()[1:] == reference


def test_a_warm_start_keeps_its_bin_numbers():
    """C and D end up in one bin; A and B fill theirs and stay in bins 2 and 3."""
    items = [("A", 10, 3), ("B", 10, 2), ("C", 5, 1), ("D", 5, 0)]
    problem = bp.BinPackingProblem(bin_capacity=10, items=[bp.Item(name, weight, bin=at) for name, weight, at in items])
    problem.warm_start = True
    config = bp.SolverConfig()
    config.stop.step_limit = 2000
    solve(problem, time_limit_seconds=10.0, random_seed=1, config=config)
    a, b, c, d = problem.assignment()
    assert c == d
    assert {a, b} == {2, 3}
