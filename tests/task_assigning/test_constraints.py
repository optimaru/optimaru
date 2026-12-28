"""Spot checks of calculate_score by hand."""

import pytest

import optimaru.task_assigning as ta
from optimaru.task_assigning.constraints import get_constraints


def _solution(task_types, employees, tasks, customers=1):
    return ta.TaskAssigningSolution(
        task_types,
        [ta.Customer(str(i)) for i in range(customers)],
        tasks,
        employees,
    )


def test_required_skill_cost():
    # The employee has skill "3", the tasks need {1,2} / {3} / {5}: 3 missing.
    solution = _solution(
        task_types=[
            ta.TaskType("1", base_duration=1, required_skills=["1", "2"]),
            ta.TaskType("2", base_duration=1, required_skills=["3"]),
            ta.TaskType("3", base_duration=1, required_skills=["5"]),
        ],
        employees=[ta.Employee("e0", skills=["3"], tasks=[0, 1, 2])],
        tasks=[
            ta.Task("1", task_type=0, customer=0, min_start_time=1, priority=ta.Priority.CRITICAL),
            ta.Task("2", task_type=1, customer=0, min_start_time=1, priority=ta.Priority.CRITICAL),
            ta.Task("3", task_type=2, customer=0, min_start_time=1, priority=ta.Priority.CRITICAL),
        ],
    )
    assert ta.calculate_score(solution).hard == -3


def test_unassigned_tasks_cost():
    # 1 of 3 tasks assigned: soft0 -2.
    solution = _solution(
        task_types=[ta.TaskType("T", base_duration=1)],
        employees=[ta.Employee("e0", tasks=[2])],
        tasks=[ta.Task(str(i + 1), task_type=0, customer=0) for i in range(3)],
    )
    assert ta.calculate_score(solution).soft0 == -2


def test_priority_task_end_time_costs():
    # HIGH affinity (x1), dur 10, minStart 1: ends at 11.
    for priority, expected in [
        (ta.Priority.CRITICAL, -44),
        (ta.Priority.MAJOR, -22),
        (ta.Priority.MINOR, -11),
    ]:
        solution = _solution(
            task_types=[ta.TaskType("T", base_duration=10)],
            employees=[ta.Employee("e0", affinity_by_customer=[ta.Affinity.HIGH], tasks=[0])],
            tasks=[ta.Task("1", task_type=0, customer=0, min_start_time=1, priority=priority)],
        )
        assert ta.calculate_score(solution).soft2 == expected


def test_squared_makespan_cost_and_shadows():
    # employee0 (MEDIUM, x2): dur 10 minStart 1 ends at 21, dur 20 minStart 2 runs 21..61. employee1 (HIGH, x1):
    # dur 1 ends at 2. soft1 = -(61^2 + 2^2) = -3725.
    solution = _solution(
        task_types=[
            ta.TaskType("A", base_duration=10),
            ta.TaskType("B", base_duration=20),
            ta.TaskType("C", base_duration=1),
        ],
        employees=[
            ta.Employee("e0", affinity_by_customer=[ta.Affinity.MEDIUM], tasks=[0, 1]),
            ta.Employee("e1", affinity_by_customer=[ta.Affinity.HIGH], tasks=[2]),
        ],
        tasks=[
            ta.Task("1", task_type=0, customer=0, min_start_time=1, priority=ta.Priority.CRITICAL),
            ta.Task("2", task_type=1, customer=0, min_start_time=2, priority=ta.Priority.MINOR),
            ta.Task("3", task_type=2, customer=0, min_start_time=1, priority=ta.Priority.CRITICAL),
        ],
    )
    assert ta.calculate_score(solution).soft1 == -3725
    assert solution.tasks[1].start_time == 21
    assert solution.tasks[1].employee == 0
    assert solution.tasks[2].employee == 1


def test_score_is_lexicographic():
    # Scores compare level by level: hard, soft0, soft1, soft2.
    solution = _solution(
        task_types=[ta.TaskType("T", base_duration=10, required_skills=["x"])],
        employees=[ta.Employee("e0", tasks=[0])],
        tasks=[ta.Task("1", task_type=0, customer=0)],
    )
    score = ta.calculate_score(solution)
    assert score.hard == -1  # lacks skill "x"
    assert not score.is_feasible()
    assert str(score) == "[-1]hard/[0/-1600/-40]soft"  # NONE x4: end 40


def test_constraints_path_reports_the_levels_past_10_to_the_7():
    # 3000 critical tasks on one employee: soft2 = 4 * (1 + ... + 3000) = 18,006,000. That is past 10^7, and it
    # still counts on soft2 alone.
    count = 3000
    solution = _solution(
        task_types=[ta.TaskType("T", base_duration=1)],
        employees=[ta.Employee("e0", affinity_by_customer=[ta.Affinity.HIGH], tasks=list(range(count)))],
        tasks=[ta.Task(str(i), task_type=0, customer=0, priority=ta.Priority.CRITICAL) for i in range(count)],
    )
    expected = ta.calculate_score(solution)
    assert (expected.hard, expected.soft0, expected.soft1, expected.soft2) == (0, 0, -(count**2), -18_006_000)
    ta.solve(solution, time_limit_seconds=0, constraints=get_constraints())
    assert solution.task_lists() == [list(range(count))]
    levels = (solution.score.hard, solution.score.soft0, solution.score.soft1, solution.score.soft2)
    assert levels == (expected.hard, expected.soft0, expected.soft1, expected.soft2)


def test_times_the_score_cannot_hold_are_refused():
    def build(min_start_time=0, base_duration=1, tasks=1):
        return _solution(
            task_types=[ta.TaskType("T", base_duration=base_duration)],
            employees=[ta.Employee("e0")],
            tasks=[ta.Task(str(i), task_type=0, customer=0, min_start_time=min_start_time) for i in range(tasks)],
        )

    assert build(min_start_time=2**20, base_duration=2**20)
    with pytest.raises(ValueError, match="min_start_time must be between 0 and 2\\^20 minutes"):
        build(min_start_time=29_000_000)  # minutes since 1970
    with pytest.raises(ValueError, match="min_start_time must be between 0"):
        build(min_start_time=-1)
    with pytest.raises(ValueError, match="base_duration must be between 0 and 2\\^26"):
        build(base_duration=2**26 + 1)
    with pytest.raises(ValueError, match="add up to more than 2\\^26 minutes"):
        build(base_duration=2**22, tasks=4)
