"""Pinned entities keep their value in the use cases that assign one value to each entity.

Each row of PINNED is a use case, the list of its entities, the value a solve assigns and the entity left free
when the others are pinned. School timetabling pins slots and blocks: tests/school_timetabling/test_pinned.py.
"""

import pytest

from ._build import use_case_module
from ._problems import small_problem
from ._settings import step_limited

PINNED = [
    ("conference_scheduling", "talks", "slot_room", 0),
    ("flight_crew_scheduling", "flight_assignments", "employee", 0),
    ("maintenance_scheduling", "jobs", "crew_date", 0),
    ("meeting_scheduling", "meeting_assignments", "grain_room", 0),
    ("project_job_scheduling", "allocations", "mode_delay", 1),
    ("tournament_scheduling", "team_assignments", "team", 0),
]
every_use_case = pytest.mark.parametrize(
    ("use_case", "entities", "value", "free"), PINNED, ids=[row[0] for row in PINNED]
)


def _values(problem, entities, value):
    return [getattr(entity, value) for entity in getattr(problem, entities)]


def _problem(use_case):
    problem = small_problem(use_case)
    return problem.to_core() if hasattr(problem, "to_core") else problem


def _reversed_plan(module, use_case, entities, value):
    """A solved problem with its values in reverse order: a plan that a solve would change."""
    problem = _problem(use_case)
    module.solve(problem, config=step_limited(module, 500), random_seed=1)
    for entity, old in zip(getattr(problem, entities), _values(problem, entities, value)[::-1], strict=True):
        setattr(entity, value, old)
    return problem


@every_use_case
def test_a_fully_pinned_plan_is_not_moved(use_case, entities, value, free):
    module = use_case_module(use_case)
    problem = _reversed_plan(module, use_case, entities, value)
    for entity in getattr(problem, entities):
        entity.pinned = True
    before = _values(problem, entities, value)
    module.solve(problem, config=step_limited(module, 2_000), random_seed=2)
    assert _values(problem, entities, value) == before


@every_use_case
def test_every_pin_holds_with_one_free_entity(use_case, entities, value, free):
    module = use_case_module(use_case)
    problem = _reversed_plan(module, use_case, entities, value)
    for index, entity in enumerate(getattr(problem, entities)):
        entity.pinned = index != free
    before = _values(problem, entities, value)
    module.solve(problem, config=step_limited(module, 2_000), random_seed=2)
    after = _values(problem, entities, value)
    del before[free], after[free]
    assert after == before


@every_use_case
@pytest.mark.parametrize("starts", [1, 2])
def test_a_pinned_entity_without_a_value_is_refused(use_case, entities, value, free, starts):
    if use_case == "project_job_scheduling":
        pytest.skip("its solver starts such an allocation in the first mode without delay")
    module = use_case_module(use_case)
    problem = _problem(use_case)
    entity = getattr(problem, entities)[0]
    entity.pinned = True
    setattr(entity, value, -1)
    with pytest.raises(ValueError, match="is pinned but has no value"):
        module.solve(problem, time_limit_seconds=0.1, parallel_solver_count=starts)
