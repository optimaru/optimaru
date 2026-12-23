"""Every use case refuses two items of one list that share an id.

Results are read by id (an assignment per shift id, a route per vehicle id), so two items with
one id would fold into one entry and what the second holds would be in no result. The lists are
found on the compiled problem itself, so a list a use case gains later is checked too; `LISTS`
pins what is found today, so a list cannot drop out of the check unnoticed.
Project job scheduling and task assigning check a problem when it is made, so there the test
calls the constructor and not `solve` or `calculate_score`.
"""

import re

import pytest
from pydantic import BaseModel

import optimaru

from ._build import use_case_module
from ._problems import small_problem

# Per use case: the lists of the small problem whose items carry a string id.
LISTS = {
    "assembly_line_balancing": ["tasks"],
    "bed_allocation": ["beds", "rooms", "stays"],
    "bin_packing": ["items"],
    "box_sizing": ["boxes", "parcels"],
    "conference_scheduling": ["rooms", "speakers", "timeslots"],
    "container_loading": ["containers", "items"],
    "employee_scheduling": ["shifts"],
    "facility_location": ["consumers", "facilities"],
    "flight_crew_scheduling": ["employees", "flight_assignments"],
    "food_packaging": ["jobs", "lines", "operators", "products"],
    "knapsack": ["items"],
    "maintenance_scheduling": ["crews", "jobs"],
    "max_cut": [],
    "meeting_scheduling": ["meeting_assignments", "meetings", "people", "rooms", "time_grains"],
    "order_picking": ["orders", "pick_tasks", "trolleys"],
    "pickup_delivery": ["deliveries", "nodes", "vehicles"],
    "project_job_scheduling": ["allocations", "jobs", "projects", "resources"],
    "quadratic_assignment": [],
    "school_timetabling": ["lessons"],
    "semiconductor_scheduling": ["lots", "machines"],
    "sports_league_scheduling": ["matches", "teams"],
    "task_assigning": ["customers", "employees", "tasks"],
    "tournament_scheduling": [],
    "vehicle_routing": ["vehicles", "visits"],
}


def _id_lists(problem) -> list[str]:
    found = []
    for name in dir(problem):
        if name.startswith(("_", "model_")):  # private, or pydantic's own attributes
            continue
        try:
            value = getattr(problem, name)
        except Exception:  # a property that needs a prepared or solved problem
            continue
        if callable(value):
            continue
        try:
            first = value[0] if len(value) >= 2 else None
        except Exception:
            continue
        if isinstance(getattr(first, "id", None), str):
            found.append(name)
    return found


# These two check a problem when it is made and hand out its lists read-only: the changed items
# go through the constructor again, as a problem built from them would.
REBUILT = {
    "project_job_scheduling": lambda p: type(p)(p.projects, p.resources, p.jobs, p.allocations),
    "task_assigning": lambda p: type(p)(p.task_types, p.customers, p.tasks, p.employees),
}

# The message of the shared check (optimaru/utils/unique_ids.hpp). The use cases that had a check
# of their own before it say it in their own words.
SHARED = "id '{shared}' is used more than once"
OWN_WORDS = {
    "bin_packing": "unique",
    "box_sizing": "unique",
    "container_loading": "unique",
    "flight_crew_scheduling": "duplicate",
    "knapsack": "unique",
    "semiconductor_scheduling": "unique",
}

# The lists Python cannot give a second id to: a change there is a skip, and only there.
FIXED_WHEN_BUILT: set[tuple[str, str]] = set()


def _with_one_id_twice(use_case: str, name: str, key: str = "id"):
    """The small problem with the first id of list `name` given to its second item too, or None
    when the compiled class does not let Python write that (the list is then safe by itself)."""
    problem = small_problem(use_case)
    items = getattr(problem, name)
    try:
        setattr(items[1], key, getattr(items[0], key))
    except (AttributeError, TypeError):
        return None
    try:
        setattr(problem, name, items)  # a list that is handed out as a copy
    except (AttributeError, TypeError):
        pass
    now = getattr(problem, name)
    return problem if getattr(now[1], key) == getattr(now[0], key) else None


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_lists_with_ids_are_the_ones_listed(use_case):
    use_case_module(use_case)  # a skip in a build narrowed to other use cases
    assert sorted(_id_lists(small_problem(use_case))) == LISTS[use_case]


@pytest.mark.parametrize(
    ("use_case", "name"), [(use_case, name) for use_case in optimaru.__all__ for name in LISTS[use_case]]
)
def test_one_id_used_twice_is_refused(use_case, name):
    module = use_case_module(use_case)
    problem = _with_one_id_twice(use_case, name)
    assert (problem is None) == ((use_case, name) in FIXED_WHEN_BUILT)
    if problem is None:
        pytest.skip(f"{use_case}: the ids of {name} are fixed when the problem is built")
    shared = getattr(problem, name)[0].id
    refusal = OWN_WORDS.get(use_case) or re.escape(SHARED.format(shared=shared))
    if use_case in REBUILT:
        with pytest.raises(ValueError, match=refusal):
            REBUILT[use_case](problem)
        return
    with pytest.raises(ValueError, match=refusal):
        module.solve(problem, time_limit_seconds=0.1)
    if isinstance(problem, BaseModel):  # the small problem is a model: calculate_score reads compiled ones
        return
    with pytest.raises(ValueError, match=refusal):
        module.calculate_score(_with_one_id_twice(use_case, name))


@pytest.mark.parametrize(
    ("use_case", "name", "key", "what"),
    [("conference_scheduling", "talks", "code", "talk"), ("employee_scheduling", "employees", "name", "employee")],
)
def test_a_list_named_by_another_field_refuses_it_twice(use_case, name, key, what):
    """A talk is named by its code and an employee by its name in every result."""
    module = use_case_module(use_case)
    problem = _with_one_id_twice(use_case, name, key)
    assert problem is not None
    shared = getattr(getattr(problem, name)[0], key)
    refusal = re.escape(f"{what} {key} '{shared}' is used more than once: every {what} needs its own {key}")
    with pytest.raises(ValueError, match=refusal):
        module.solve(problem, time_limit_seconds=0.1)
    with pytest.raises(ValueError, match=refusal):
        module.calculate_score(_with_one_id_twice(use_case, name, key))


def test_two_departments_with_one_id_are_refused():
    """The small bed plan has one department, so the lists above do not reach this check."""
    bed_allocation = use_case_module("bed_allocation")
    plan = small_problem("bed_allocation")
    department = plan.departments[0]
    twice = type(plan)([department, department], plan.rooms, plan.beds, plan.stays)
    with pytest.raises(ValueError, match=f"department id '{department.id}' is used more than once"):
        bed_allocation.calculate_score(twice)


def test_two_same_station_groups_with_one_id_are_refused():
    """The small line has no groups, so the lists above do not reach this check."""
    line = use_case_module("assembly_line_balancing")
    problem = small_problem("assembly_line_balancing")
    problem.same_station_groups = [line.TaskGroup("G", [0, 1]), line.TaskGroup("G", [2, 3])]
    with pytest.raises(ValueError, match="same-station group id 'G' is used more than once"):
        line.calculate_score(problem)
