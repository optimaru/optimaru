"""Hand-computed cases, from the pydantic model through the engine's score and constraint_costs()."""

import pytest

import optimaru.project_job_scheduling as pj
from optimaru.project_job_scheduling.models import (
    AllocationModel,
    ExecutionModeModel,
    JobModel,
    ProjectJobScheduleModel,
    ProjectModel,
    ResourceModel,
    ResourceRequirementModel,
)


def _job(job_id, duration, requirement, successors=(), job_type="STANDARD"):
    reqs = [ResourceRequirementModel(resource_id="R", requirement=requirement)] if requirement else []
    return JobModel(
        id=job_id,
        project_id="P",
        job_type=job_type,
        execution_modes=[ExecutionModeModel(id=f"m{job_id}", duration=duration, resource_requirements=reqs)],
        successor_job_ids=list(successors),
    )


def _schedule(jobs, delays, renewable, critical_path_duration=0, capacity=10):
    """One project, one resource. delays[job_id] None = unassigned."""
    allocations = [
        AllocationModel(
            id=j.id,
            job_id=j.id,
            execution_mode_id=None if delays.get(j.id) is None else j.execution_modes[0].id,
            delay=delays.get(j.id),
        )
        for j in jobs
    ]
    return ProjectJobScheduleModel(
        projects=[ProjectModel(id="P", release_date=0, critical_path_duration=critical_path_duration)],
        resources=[
            ResourceModel(id="R", capacity=capacity, renewable=renewable, project_id="P"),
        ],
        jobs=jobs,
        allocations=allocations,
    )


def _raw(core):
    """{name: raw total}."""
    return {name: entry["costs"] for name, entry in pj.constraint_costs(core).items()}


def test_non_renewable_resource_capacity_cost():
    # Demand 7 + 6 on a non-renewable capacity of 10: 3 over.
    model = _schedule(
        [_job("1", 10, 7), _job("2", 10, 6)],
        {"1": 100, "2": 100},
        renewable=False,
    )
    core = model.to_core()
    score = pj.calculate_score(core)
    assert (score.hard, score.medium, score.soft) == (-3, 0, 0)
    assert _raw(core)["non_renewable_resource_capacity_cost"] == [3.0]


def test_non_renewable_resource_capacity_cost_within_capacity():
    model = _schedule(
        [_job("1", 10, 7), _job("2", 10, 6)],
        {"1": 100, "2": 100},
        renewable=False,
        capacity=13,
    )
    core = model.to_core()
    assert _raw(core)["non_renewable_resource_capacity_cost"] == [0.0]
    assert pj.calculate_score(core).hard == 0


def test_renewable_resource_capacity_cost():
    # Two jobs of 10 days at delay 100, after predecessors of 1 and 2 days, demand 7 / 5 on a capacity of 10: 9
    # shared days x 2 = 18.
    model = _schedule(
        [
            _job("p1", 1, 0, successors=["1"]),
            _job("p2", 2, 0, successors=["2"]),
            _job("1", 10, 7),
            _job("2", 10, 5),
        ],
        {"p1": 0, "p2": 0, "1": 100, "2": 100},
        renewable=True,
    )
    core = model.to_core()
    score = pj.calculate_score(core)
    assert (score.hard, score.medium, score.soft) == (-18, 0, 0)
    assert _raw(core)["renewable_resource_capacity_cost"] == [18.0]
    solved = type(model).from_core(core)
    by_id = {a.id: a for a in solved.allocations}
    assert (by_id["1"].start_date, by_id["1"].end_date) == (101, 111)
    assert (by_id["2"].start_date, by_id["2"].end_date) == (102, 112)


def test_project_delay_cost_and_makespan_cost():
    # SINKs end on 111 / 112, the critical path on 100: medium 11 + 12 = 23, soft 112, and the renewable overlap
    # of 18 as above.
    model = _schedule(
        [
            _job("p1", 1, 0, successors=["1"]),
            _job("p2", 2, 0, successors=["2"]),
            _job("1", 10, 7, job_type="SINK"),
            _job("2", 10, 5, job_type="SINK"),
        ],
        {"p1": 0, "p2": 0, "1": 100, "2": 100},
        renewable=True,
        critical_path_duration=100,
    )
    core = model.to_core()
    score = pj.calculate_score(core)
    assert (score.hard, score.medium, score.soft) == (-18, -23, -112)
    assert _raw(core) == {
        "non_renewable_resource_capacity_cost": [0.0],
        "renewable_resource_capacity_cost": [18.0],
        "project_delay_cost": [23.0],
        "makespan_cost": [112.0],
    }


def test_project_delay_cost_not_positive():
    # The critical path ends later (155): no delay, the makespan stays.
    model = _schedule(
        [
            _job("p1", 1, 0, successors=["1"]),
            _job("p2", 2, 0, successors=["2"]),
            _job("1", 10, 7, job_type="SINK"),
            _job("2", 10, 5, job_type="SINK"),
        ],
        {"p1": 0, "p2": 0, "1": 100, "2": 100},
        renewable=True,
        critical_path_duration=155,
    )
    core = model.to_core()
    score = pj.calculate_score(core)
    assert (score.hard, score.medium, score.soft) == (-18, 0, -112)
    assert _raw(core)["project_delay_cost"] == [0.0]
    assert _raw(core)["makespan_cost"] == [112.0]


def test_makespan_cost_zero():
    # Only milestones of duration 0: the project ends on day 0.
    model = _schedule(
        [_job("s", 0, 0, successors=["t"], job_type="SOURCE"), _job("t", 0, 0, job_type="SINK")],
        {"s": 0, "t": 0},
        renewable=True,
    )
    core = model.to_core()
    assert _raw(core)["makespan_cost"] == [0.0]
    score = pj.calculate_score(core)
    assert (score.hard, score.medium, score.soft) == (0, 0, 0)


def test_unassigned_contributes_nothing():
    # An unassigned allocation uses no resource and takes no time.
    model = _schedule(
        [_job("a", 2, 1, successors=["b"]), _job("b", 5, 9), _job("c", 3, 9)],
        {"a": 1, "b": None, "c": None},
        renewable=True,
        capacity=1,
    )
    core = model.to_core()
    score = pj.calculate_score(core)
    assert (score.hard, score.medium, score.soft) == (0, 0, 0)
    solved = type(model).from_core(core)
    by_id = {a.id: a for a in solved.allocations}
    assert (by_id["b"].start_date, by_id["b"].end_date) == (3, 3)


def test_requirements_that_could_overflow_the_daily_sum_are_refused():
    # Two jobs of 2^30 + 1 on the same days would overflow a 32-bit sum.
    big = 2**30 + 1
    model = _schedule([_job("1", 10, big), _job("2", 10, big)], {"1": 0, "2": 0}, renewable=True, capacity=10)
    with pytest.raises(ValueError, match="resource R: .*add up to more than 2\\^31 - 1"):
        model.to_core()  # the compiled schedule is prepared when it is built
    # One below the bound, the requirements are scored exactly.
    half = 2**30 - 6
    core = _schedule(
        [_job("1", 10, half), _job("2", 10, half)], {"1": 0, "2": 0}, renewable=True, capacity=10
    ).to_core()
    assert pj.calculate_score(core).hard == -(2 * half - 10) * 10
