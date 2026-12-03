"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

from optimaru import max_cut
from optimaru.max_cut.constraints import DisruptionCost, get_constraints
from optimaru.max_cut.models import EdgeModel

from .test_solve import demo


def _grown():
    """The demo with two new vertices (one per side, so the exact size bounds grow by one)."""
    problem = demo()
    problem.vertices += ["X", "Y"]
    problem.edges += [EdgeModel(source="X", target="A", weight=3), EdgeModel(source="Y", target="B", weight=2)]
    problem.min_partition_size = problem.max_partition_size = problem.max_partition_size + 1
    return problem


def _moved(plan, earlier):
    return sorted(vertex for vertex, side in earlier.partition.items() if plan.partition.get(vertex) != side)


def test_the_report_counts_the_vertices_that_changed_side():
    reference = max_cut.solve(demo(), time_limit_seconds=0.2, random_seed=1)
    assert max_cut.disruption(reference, reference) == (0, {}, None)
    changed = reference.model_copy(deep=True)
    zero = next(vertex for vertex, side in changed.partition.items() if side == 0 and vertex != "A")
    one = next(vertex for vertex, side in changed.partition.items() if side == 1)
    changed.partition[zero], changed.partition[one] = 1, 0
    report = max_cut.disruption(changed, reference)
    assert report.changed == len(_moved(changed, reference)) == 2
    assert report.by_unit == {0: 1, 1: 1}


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_sides_of_a_grown_problem(as_dict):
    reference = max_cut.solve(demo(), time_limit_seconds=0.2, random_seed=1)
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = max_cut.solve(_grown(), time_limit_seconds=0.2, random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert max_cut.disruption(kept, reference).changed == 0
