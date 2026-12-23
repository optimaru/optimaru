"""Every use case refuses two items of one list that share an id.

Results are read by id (an assignment per shift id, a route per vehicle id), so two items with
one id would fold into one entry and what the second holds would be in no result. The lists are
found on the compiled problem itself, so a list a use case gains later is checked too; `LISTS`
pins what is found today, so a list cannot drop out of the check unnoticed.
"""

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

REFUSAL = "more than once|[Dd]uplicate|already|unique"


def _with_one_id_twice(use_case: str, name: str):
    """The small problem with the first id of list `name` given to its second item too, or None
    when the compiled class does not let Python write that (the list is then safe by itself)."""
    problem = small_problem(use_case)
    items = getattr(problem, name)
    try:
        items[1].id = items[0].id
    except (AttributeError, TypeError):
        return None
    try:
        setattr(problem, name, items)  # a list that is handed out as a copy
    except (AttributeError, TypeError):
        pass
    now = getattr(problem, name)
    return problem if now[1].id == now[0].id else None


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_lists_with_ids_are_the_ones_listed(use_case):
    assert sorted(_id_lists(small_problem(use_case))) == LISTS[use_case]


@pytest.mark.parametrize(
    ("use_case", "name"), [(use_case, name) for use_case in optimaru.__all__ for name in LISTS[use_case]]
)
def test_one_id_used_twice_is_refused(use_case, name):
    module = use_case_module(use_case)
    problem = _with_one_id_twice(use_case, name)
    if problem is None:
        pytest.skip(f"{use_case}: the ids of {name} are fixed when the problem is built")
    if use_case in REBUILT:
        with pytest.raises(ValueError, match=REFUSAL):
            REBUILT[use_case](problem)
        return
    with pytest.raises(ValueError, match=REFUSAL):
        module.solve(problem, time_limit_seconds=0.1)
    if isinstance(problem, BaseModel):  # the small problem is a model: calculate_score reads compiled ones
        return
    with pytest.raises(ValueError, match=REFUSAL):
        module.calculate_score(_with_one_id_twice(use_case, name))
