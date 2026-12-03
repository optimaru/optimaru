"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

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
