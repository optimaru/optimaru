"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

import optimaru.container_loading as cl
from optimaru.container_loading.constraints import DisruptionCost, get_constraints
from optimaru.container_loading.models import ContainerLoadingProblemModel

from .._settings import step_limited

#: Two containers where one would do: a plan a plain solve would not keep.
SPREAD = {"containers": [{"id": "c0", "items": ["i0", "i1", "i2"]}, {"id": "c1", "items": ["i3", "i4", "i5"]}]}
SPREAD_ORDERS = {container["id"]: container["items"] for container in SPREAD["containers"]}


def _problem(item_count=6) -> ContainerLoadingProblemModel:
    return ContainerLoadingProblemModel(
        containers=[{"id": f"c{c}", "length": 10, "width": 10, "height": 10} for c in range(3)],
        items=[{"id": f"i{i}", "length": 5, "width": 5, "height": 5} for i in range(item_count)],
    )


def _orders(solved) -> dict[str, list[str]]:
    return {container.id: container.items for container in solved.containers if container.items}


def test_the_report_counts_the_items_that_left_their_container_and_the_new_predecessors():
    solved = cl.solve(_problem(), config=cl.SolverConfig(stop={"time_limit_seconds": 0}))
    assert _orders(solved) == {"c0": ["i0", "i1", "i2", "i3", "i4", "i5"]}
    assert cl.disruption(solved, solved) == (0, {}, 0)
    # i3, i4 and i5 left c1; of them only i3 has another predecessor (i2, not the start of c1).
    assert cl.disruption(solved, SPREAD) == (3, {"c1": 3}, 1)


def test_the_instances_of_a_type_are_units_by_position():
    problem = ContainerLoadingProblemModel(
        containers=[{"id": "pallet", "length": 10, "width": 10, "height": 10, "quantity": 2}],
        items=[{"id": f"i{i}", "length": 5, "width": 5, "height": 5} for i in range(4)],
    )
    solved = cl.solve(problem, config=cl.SolverConfig(stop={"time_limit_seconds": 0}))
    reference = {"containers": [{"id": "pallet", "instances": [{"items": ["i0", "i1"]}, {"items": ["i2", "i3"]}]}]}
    report = cl.disruption(solved, reference)
    assert report.changed == 2 and report.by_unit == {"pallet#2": 2}


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_containers_of_a_grown_problem(as_dict):
    reference = cl.solve(cl.with_initial_solution(_problem(), SPREAD), time_limit_seconds=0)
    assert _orders(reference) == SPREAD_ORDERS
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = cl.solve(_problem(7), config=step_limited(cl, 2_000), random_seed=2, constraints=picks)  # one item more
    orders = _orders(kept)
    assert set(orders["c0"]) >= {"i0", "i1", "i2"} and set(orders["c1"]) >= {"i3", "i4", "i5"}
    assert cl.disruption(kept, reference).changed == 0
    assert kept.score_hard == 0
