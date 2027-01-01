"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

from optimaru.order_picking import disruption
from optimaru.order_picking.constraints import DisruptionCost, get_constraints
from optimaru.order_picking.models import (
    LocationModel,
    OrderModel,
    OrderPickingRequest,
    OrderPickingResponse,
    ProductModel,
    TrolleyModel,
    solve_request,
)

from .._settings import STEP_LIMITED


def _spot(column: str, row: int) -> LocationModel:
    return LocationModel(column=column, shelving_row=1, side="LEFT", row=row)


def _request(*extra: OrderModel, seed: int = 1) -> OrderPickingRequest:
    spots = [("B", 2), ("C", 3), ("D", 1), ("D", 2), ("E", 1), ("A", 3)]
    items = [ProductModel(id=f"p{i}", volume=1000, location=_spot(*place)) for i, place in enumerate(spots)]
    return OrderPickingRequest(
        solver_parameters=STEP_LIMITED,
        random_seed=seed,
        trolleys=[
            TrolleyModel(id=name, bucket_count=4, bucket_capacity=48000, location=_spot("A", 0)) for name in ("1", "2")
        ],
        orders=[OrderModel(id="first", items=items[:3]), OrderModel(id="second", items=items[3:]), *extra],
    )


def _trolley_of(solution: OrderPickingResponse) -> dict[str, str]:
    return {stop.pick_task_id: trolley for trolley, stops in solution.routes.items() for stop in stops}


def _moved(plan: OrderPickingResponse, earlier: OrderPickingResponse) -> list[str]:
    before, after = _trolley_of(earlier), _trolley_of(plan)
    return sorted(task for task, trolley in before.items() if after.get(task) != trolley)


def test_the_report_counts_the_pick_tasks_that_left_their_trolley():
    request = _request()
    reference = solve_request(request)
    assert disruption(request, reference, reference) == (0, {}, 0)
    changed = reference.model_copy(deep=True)
    source = next(trolley for trolley, stops in changed.routes.items() if stops)
    target = next(trolley for trolley in changed.routes if trolley != source)
    stop = changed.routes[source].pop(0)
    changed.routes[target].append(stop)
    report = disruption(request, changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 1
    assert report.by_unit == {source: 1}
    assert report.reordered >= 1  # its own predecessor changed at least


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_trolleys_of_a_grown_request(as_dict):
    reference = solve_request(_request())
    new_order = OrderModel(id="third", items=[ProductModel(id="p9", volume=1000, location=_spot("C", 1))])
    grown = _request(new_order, seed=2)  # a new pick task: it never counts
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = solve_request(grown, constraints=picks)
    assert _moved(kept, reference) == []
    assert disruption(grown, kept, reference).changed == 0
