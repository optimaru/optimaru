"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

from optimaru import knapsack
from optimaru.knapsack.constraints import DisruptionCost, get_constraints
from optimaru.knapsack.models import ItemModel

from .test_solve import demo


def _grown():
    """The demo with one more item, light and valuable: new, so choosing it never counts."""
    problem = demo()
    problem.items.append(ItemModel(id="new-item", weight=1, value=5))
    return problem


def _flipped(plan, earlier):
    chosen = {item.id: item.selected for item in earlier.items}
    return sorted(item.id for item in plan.items if item.id in chosen and item.selected != chosen[item.id])


def test_the_report_counts_the_items_whose_selection_flipped():
    reference = knapsack.solve(demo(), time_limit_seconds=0.2, random_seed=1)
    assert knapsack.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    selected = next(item for item in changed.items if item.selected)
    left_out = next(item for item in changed.items if not item.selected)
    selected.selected, left_out.selected = False, True
    report = knapsack.disruption(changed, reference)
    assert report.changed == len(_flipped(changed, reference)) == 2
    assert report.by_unit == {True: 1, False: 1}


def test_items_the_reference_leaves_out_never_count():
    reference = knapsack.solve(demo(), time_limit_seconds=0.2, random_seed=1).model_dump(mode="json")
    grown = _grown()
    for item in grown.items:
        item.selected = any(entry["id"] == item.id and entry["selected"] for entry in reference["items"])
    grown.items[-1].selected = True
    assert knapsack.disruption(grown, reference).changed == 0


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_selection_of_a_grown_problem(as_dict):
    reference = knapsack.solve(demo(), time_limit_seconds=0.2, random_seed=1)
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = knapsack.solve(_grown(), time_limit_seconds=0.2, random_seed=2, constraints=picks)
    assert _flipped(kept, reference) == []
    assert knapsack.disruption(kept, reference).changed == 0
