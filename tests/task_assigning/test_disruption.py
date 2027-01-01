"""Minimal-disruption replanning: `DisruptionCost` with a reference plan, and `disruption()`."""

import pytest

import optimaru.task_assigning as ta
from optimaru.task_assigning.constraints import DisruptionCost, get_constraints
from optimaru.task_assigning.demo import generate_demo_data
from optimaru.task_assigning.models import TaskModel

from .._settings import step_limited


def _grown():
    problem = generate_demo_data()
    last = problem.tasks[-1]
    problem.tasks.append(TaskModel(id="new", task_type_code=last.task_type_code, customer_id=last.customer_id))
    return problem


def _moved(plan, earlier):
    owner = {task: employee.id for employee in earlier.employees for task in employee.tasks}
    now = {task: employee.id for employee in plan.employees for task in employee.tasks}
    return sorted(task for task, employee in owner.items() if now.get(task) != employee)


@pytest.fixture(scope="module")
def reference():
    return ta.solve(generate_demo_data(), config=step_limited(ta, 10_000), random_seed=1)


def test_the_report_counts_the_tasks_that_left_their_employee_and_the_reordered_ones(reference):
    assert ta.disruption(reference, reference) == (0, {}, 0)
    changed = reference.model_copy(deep=True)
    giver = next(employee for employee in changed.employees if len(employee.tasks) >= 3)
    taker = next(employee for employee in changed.employees if employee is not giver)
    task = giver.tasks.pop(0)  # its successor gets another predecessor too
    taker.tasks.append(task)
    report = ta.disruption(changed, reference)
    assert (report.changed, report.by_unit) == (1, {giver.id: 1})
    assert report.reordered == 2  # the moved task and the one that followed it


@pytest.mark.parametrize("as_dict", [False, True])
def test_a_heavy_disruption_cost_keeps_the_reference_tasks_of_a_grown_problem(reference, as_dict):
    given = reference.model_dump(mode="json") if as_dict else reference
    # Hard, because a soft weight of 1000 does not outweigh this use case's other costs on a solve from scratch.
    picks = [*get_constraints(), DisruptionCost(reference=given, weight=1000, level="hard")]
    kept = ta.solve(_grown(), config=step_limited(ta, 10_000), random_seed=2, constraints=picks)
    assert _moved(kept, reference) == []
    assert ta.disruption(kept, reference).changed == 0
