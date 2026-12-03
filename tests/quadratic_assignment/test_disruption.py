"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

import optimaru.quadratic_assignment as qap
from optimaru.quadratic_assignment.constraints import DisruptionCost, get_constraints
from optimaru.quadratic_assignment.models import QuadraticAssignmentProblemModel


def _problem(size: int) -> QuadraticAssignmentProblemModel:
    return QuadraticAssignmentProblemModel(
        facilities=[f"F{i}" for i in range(size)],
        locations=[f"L{i}" for i in range(size)],
        flows=[[0 if i == j else (i * 3 + j * 5) % 7 + 1 for j in range(size)] for i in range(size)],
        distances=[[abs(i - j) * ((i + j) % 3 + 1) for j in range(size)] for i in range(size)],
    )


def _moved(plan, earlier):
    where = {facility: location for location, facility in earlier.assignment.items()}
    now = {facility: location for location, facility in plan.assignment.items()}
    return sorted(facility for facility, location in where.items() if now.get(facility) != location)


@pytest.fixture(scope="module")
def reference():
    return qap.solve(_problem(6), time_limit_seconds=0.2, random_seed=1)


def test_the_report_counts_the_facilities_that_left_their_location(reference):
    assert qap.disruption(reference, reference) == (0, {}, None)
    swapped = reference.model_copy(deep=True)
    swapped.assignment["L0"], swapped.assignment["L1"] = swapped.assignment["L1"], swapped.assignment["L0"]
    report = qap.disruption(swapped, reference)
    assert report == (2, {"L0": 1, "L1": 1}, None)
    assert _moved(swapped, reference) == sorted([reference.assignment["L0"], reference.assignment["L1"]])


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_locations_of_a_grown_problem(reference, as_dict):
    # One facility and one location more: the reference leaves the new location empty.
    grown = _problem(7)
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = qap.solve(grown, time_limit_seconds=0.3, random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert qap.disruption(kept, reference).changed == 0
