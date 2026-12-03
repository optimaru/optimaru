"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`.

The search value of an operation is its machine option and its decode priority rank; a
reference schedule's values are what a warm start reads from it (`models.search_values`)."""

import pytest

import optimaru.semiconductor_scheduling as fab
from optimaru.semiconductor_scheduling.constraints import DisruptionCost, get_constraints
from optimaru.semiconductor_scheduling.models import (
    LotModel,
    MachineOptionModel,
    OperationModel,
    search_values,
)

from .test_semiconductor_scheduling import _fab_problem


def _grown():
    problem = _fab_problem(with_assignments=False)
    new = OperationModel(id="DIFF", family="Y", eligible_machines=[MachineOptionModel(machine_id="F1", duration=5)])
    problem.lots.append(LotModel(id="L4", product="P2", release_time=0, due_time=40, operations=[new]))
    return problem


def test_search_values_rank_the_start_times_and_leave_out_what_the_plan_does_not_schedule():
    planned = _fab_problem(with_assignments=True)
    # rows L1/PHOTO, L1/DIFF, L2/PHOTO, L2/DIFF, L3/DIFF; one option each (K = 1): value = rank
    assert search_values(planned, planned) == [0, 2, 1, 3, 4]
    assert search_values(_grown(), planned) == [0, 2, 1, 3, 4, -1]


def test_the_report_counts_the_operations_whose_priority_changed():
    reference = _fab_problem(with_assignments=True)
    assert fab.disruption(reference, reference) == (0, {}, None)
    swapped = reference.model_copy(deep=True)
    first, second = swapped.assignments[0], swapped.assignments[2]  # L1/PHOTO at 0, L2/PHOTO at 2
    (first.start, first.end), (second.start, second.end) = (second.start, second.end), (first.start, first.end)
    assert fab.disruption(swapped, reference) == (2, {0: 1, 1: 1}, None)


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_order_of_a_grown_problem(as_dict):
    reference = fab.solve(_fab_problem(with_assignments=False), time_limit_seconds=0.1, random_seed=1)
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = fab.solve(_grown(), time_limit_seconds=0.3, random_seed=2, constraints=picks)
    assert fab.disruption(kept, reference).changed == 0
