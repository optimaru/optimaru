"""Durations that could leave int64 and stations far past the task count are refused."""

import pytest

from optimaru import assembly_line_balancing as alb

LIMIT = 1 << 20  # AssemblyLineBalancingProblem::kMaxStations


def problem(durations=(3, 4), **task_arguments):
    tasks = [alb.Task(f"t{i}", duration, **task_arguments) for i, duration in enumerate(durations)]
    return alb.AssemblyLineBalancingProblem(10, tasks)


def test_durations_that_add_up_past_2_53_are_refused():
    p = problem(durations=(2**62, 2**62))
    with pytest.raises(ValueError, match="task durations add up to more than 2\\^53"):
        alb.calculate_score(p)
    with pytest.raises(ValueError, match="task durations add up to more than 2\\^53"):
        alb.solve(p, time_limit_seconds=0.1)


def test_a_station_far_past_the_task_count_is_refused():
    p = problem()
    with pytest.raises(ValueError, match=f"task 't0': station 2000000000 is outside -1..{LIMIT - 1}"):
        p.set_assignment([2_000_000_000, 0])  # sized station_loads() before: ~16 GB
    assert p.assignment() == [-1, -1]
    tasks = p.tasks
    tasks[0].station = 2_000_000_000  # written past set_assignment
    p.tasks = tasks
    for call in (p.station_loads, p.stations_used, lambda: alb.calculate_score(p), lambda: alb.constraint_costs(p)):
        with pytest.raises(ValueError, match="task 't0': station 2000000000 is outside"):
            call()


def test_a_fixed_station_far_past_the_task_count_is_refused():
    p = problem(fixed_station=2_000_000_000)
    with pytest.raises(ValueError, match=f"fixed_station must be below {LIMIT}"):
        alb.solve(p, time_limit_seconds=0.1)


def test_stations_past_the_task_count_still_score():
    p = problem()
    p.set_assignment([5, 0])
    assert p.station_loads() == [4, 0, 0, 0, 0, 3]
    assert alb.calculate_score(p).hard == 0
