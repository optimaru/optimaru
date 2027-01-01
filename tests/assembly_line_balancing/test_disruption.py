"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

from optimaru import assembly_line_balancing
from optimaru.assembly_line_balancing import disruption, solve
from optimaru.assembly_line_balancing.constraints import DisruptionCost, get_constraints
from optimaru.assembly_line_balancing.models import AssemblyLineBalancingProblemModel, TaskModel

from .._settings import step_limited


def _problem(*extra) -> AssemblyLineBalancingProblemModel:
    durations = (4, 3, 5, 2, 6, 3, 4, 2)
    tasks = [TaskModel(id=f"T{index}", duration=duration) for index, duration in enumerate(durations)]
    return AssemblyLineBalancingProblemModel(
        cycle_time=10,
        tasks=[*tasks, *extra],
        precedences=[{"before": "T0", "after": "T1"}, {"before": "T1", "after": "T4"}],
    )


def _moved(plan, earlier):
    stations = {task.id: task.station for task in earlier.tasks}
    return sorted(task.id for task in plan.tasks if task.id in stations and task.station != stations[task.id])


def test_the_report_counts_the_tasks_that_left_their_station():
    reference = solve(_problem(), config=step_limited(assembly_line_balancing, 10_000), random_seed=1)
    assert disruption(reference, reference) == (0, {}, None)
    swapped = reference.model_copy(deep=True)
    first = swapped.tasks[0]
    second = next(task for task in swapped.tasks if task.station != first.station)
    third = next(task for task in swapped.tasks[1:] if task is not second)
    left = {first.station: 1, second.station: 1}
    left[third.station] = left.get(third.station, 0) + 1
    first.station, second.station = second.station, first.station
    third.station = -1  # unassigned: it left its station too
    report = disruption(swapped, reference)
    assert report.changed == len(_moved(swapped, reference)) == 3
    assert report.by_unit == left  # keyed by the station index the tasks left


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_stations_of_a_grown_problem(as_dict):
    reference = solve(_problem(), config=step_limited(assembly_line_balancing, 10_000), random_seed=1)
    grown = _problem(TaskModel(id="new", duration=1))  # a new task: it never counts
    given = reference.model_dump(mode="json") if as_dict else reference
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000)]
    kept = solve(grown, config=step_limited(assembly_line_balancing, 10_000), random_seed=2, constraints=picks)
    assert kept.score_hard == 0
    assert _moved(kept, reference) == []
    assert disruption(kept, reference).changed == 0
