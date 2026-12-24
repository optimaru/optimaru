"""Every use case refuses two items of one list that share an id.

Results are read by id (an assignment per shift id, a route per vehicle id), so two items with
one id would fold into one entry and what the second holds would be in no result. The lists are
found on the compiled problem itself, so a list a use case gains later is checked too; `LISTS`
pins what is found today, so a list cannot drop out of the check unnoticed. What names an item
is its `id`, text or a whole number, else its `code`, else its `name` (`KEYS`): a conference talk
has a code, a tournament's team a name and its team assignments a number.
Every case reads the compiled problem, also where the small problem is a pydantic model
(`_compiled`): a model refuses a repeated id in its own validation, which says nothing about the
compiled problem behind it. The models have their own cases further down.
Project job scheduling and task assigning check a problem when it is made, so there the test
calls the constructor and not the functions that solve and score.
Not reached from here: a list the small problem gives fewer than two items (two of them have a
case of their own at the end), a list of bare ids (max cut's `vertex_ids`) and an item named by
another member (a flight's `flight_number`).
"""

import functools
import re

import pytest
from pydantic import BaseModel

import optimaru

from ._build import use_case_module
from ._problems import small_problem

# What names an item, the most telling first: beside an id or a code, a name is a label (a
# room's, a speaker's, an airport's) that two items may share.
KEYS = ("id", "code", "name")

# Per use case: the lists of the compiled small problem whose items carry a key, and the key.
LISTS = {
    "assembly_line_balancing": {"tasks": "id"},
    "bed_allocation": {"beds": "id", "rooms": "id", "stays": "id"},
    "bin_packing": {"items": "id"},
    "box_sizing": {"boxes": "id", "parcels": "id"},
    "conference_scheduling": {"rooms": "id", "speakers": "id", "talks": "code", "timeslots": "id"},
    "container_loading": {"containers": "id", "items": "id"},
    "employee_scheduling": {"employees": "name", "shifts": "id"},
    "facility_location": {"consumers": "id", "facilities": "id"},
    "flight_crew_scheduling": {"airports": "code", "employees": "id", "flight_assignments": "id"},
    "food_packaging": {"jobs": "id", "lines": "id", "operators": "id", "products": "id"},
    "knapsack": {"items": "id"},
    "maintenance_scheduling": {"crews": "id", "jobs": "id"},
    "max_cut": {},
    "meeting_scheduling": {
        "meeting_assignments": "id",
        "meetings": "id",
        "people": "id",
        "rooms": "id",
        "time_grains": "id",
    },
    "order_picking": {"orders": "id", "pick_tasks": "id", "trolleys": "id"},
    "pickup_delivery": {"deliveries": "id", "nodes": "id", "vehicles": "id"},
    "project_job_scheduling": {"allocations": "id", "jobs": "id", "projects": "id", "resources": "id"},
    "quadratic_assignment": {"facilities": "id", "locations": "id"},
    "school_timetabling": {"lessons": "id"},
    "semiconductor_scheduling": {"lots": "id", "machines": "id"},
    "sports_league_scheduling": {"matches": "id", "teams": "id"},
    "task_assigning": {"customers": "id", "employees": "id", "task_types": "code", "tasks": "id"},
    "tournament_scheduling": {"team_assignments": "id", "teams": "name"},
    "vehicle_routing": {"vehicles": "id", "visits": "id"},
}

# Found by their code, and still taken twice by the compiled problem: it refers to these by
# position and reads no result by their code. Only the model refers to them by code, and the
# model refuses a repeated one ("duplicate airport code", "duplicate task type code"). Pinned,
# so that a list joins the check the day its compiled problem refuses it too.
BY_POSITION = {("flight_crew_scheduling", "airports"), ("task_assigning", "task_types")}

# The small problems that are pydantic models: the lists their validation keeps free of a
# repeated key, and the key (None: the list holds the ids themselves).
MODELS = {
    "flight_crew_scheduling": {
        "airports": "code",
        "employees": "id",
        "flight_assignments": "id",
        "flights": "flight_number",
    },
    "knapsack": {"items": "id"},
    "quadratic_assignment": {"facilities": None, "locations": None},
    "semiconductor_scheduling": {"lots": "id", "machines": "id"},
}


def _compiled(use_case: str):
    """The small problem as the compiled problem the engine reads: `to_core()` of one that is a model."""
    problem = small_problem(use_case)
    return problem.to_core() if isinstance(problem, BaseModel) else problem


def _key_of(item) -> str | None:
    for key in KEYS:
        held = getattr(item, key, None)
        if isinstance(held, (str, int)) and not isinstance(held, bool):
            return key
    return None


def _keyed_lists(problem) -> dict[str, str]:
    found = {}
    for name in dir(problem):
        if name.startswith("_"):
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
        key = _key_of(first)
        if key is not None:
            found[name] = key
    return found


# These two check a problem when it is made and hand out its lists read-only: the changed items
# go through the constructor again, as a problem built from them would.
REBUILT = {
    "project_job_scheduling": lambda p: type(p)(p.projects, p.resources, p.jobs, p.allocations),
    "task_assigning": lambda p: type(p)(p.task_types, p.customers, p.tasks, p.employees),
}

# The message of the shared check (optimaru/utils/unique_ids.hpp). The use cases that had a check
# of their own before it say it in their own words, and so do the models.
SHARED = "{key} '{shared}' is used more than once"
OWN_WORDS = {
    "bin_packing": "unique",
    "box_sizing": "unique",
    "container_loading": "unique",
}
MODEL_WORDS = "duplicate|unique"

# The lists Python cannot give a second id to: a change there is a skip, and only there. The
# items of a compiled semiconductor schedule are read-only, so its constructor is the only way
# in; it is reached through the model (`to_core()` hands it the lists) in the models' cases.
FIXED_WHEN_BUILT = {("semiconductor_scheduling", "lots"), ("semiconductor_scheduling", "machines")}


def _with_one_key_twice(use_case: str, name: str, key: str):
    """The compiled small problem with the key of the first item of list `name` given to its
    second item too, or None when the compiled class does not let Python write that."""
    problem = _compiled(use_case)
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


@functools.cache
def _a_place_to_ask_about(use_case: str):
    """An id `recommend_placements` knows in the small problem: the first one `explain_placements` names."""
    explained = use_case_module(use_case).explain_placements(_compiled(use_case))
    return (explained["placed"] + explained["unplaced"] + explained["skipped"])[0]["id"]


def _model_with_one_key_twice(use_case: str, name: str):
    """The small problem, a model, with the key of the first item of list `name` on its second too."""
    model = small_problem(use_case)
    items = getattr(model, name)
    key = MODELS[use_case][name]
    if key is None:
        items[1] = items[0]
    else:
        setattr(items[1], key, getattr(items[0], key))
    return model


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_lists_with_ids_are_the_ones_listed(use_case):
    use_case_module(use_case)  # a skip in a build narrowed to other use cases
    assert _keyed_lists(_compiled(use_case)) == LISTS[use_case]
    assert isinstance(small_problem(use_case), BaseModel) == (use_case in MODELS)
    assert {name for case, name in BY_POSITION | FIXED_WHEN_BUILT if case == use_case} <= set(LISTS[use_case])


@pytest.mark.parametrize(
    ("use_case", "name"),
    [
        (use_case, name)
        for use_case in optimaru.__all__
        for name in LISTS[use_case]
        if (use_case, name) not in BY_POSITION
    ],
)
def test_one_id_used_twice_is_refused(use_case, name):
    module = use_case_module(use_case)
    key = LISTS[use_case][name]
    twice = functools.partial(_with_one_key_twice, use_case, name, key)
    problem = twice()
    assert (problem is None) == ((use_case, name) in FIXED_WHEN_BUILT)
    if problem is None:
        pytest.skip(f"{use_case}: the ids of {name} are fixed when the problem is built")
    shared = getattr(getattr(problem, name)[0], key)
    refusal = OWN_WORDS.get(use_case) or re.escape(SHARED.format(key=key, shared=shared))
    if use_case in REBUILT:
        with pytest.raises(ValueError, match=refusal):
            REBUILT[use_case](problem)
        return
    # Every call that solves or scores reads the problem as it is then.
    with pytest.raises(ValueError, match=refusal):
        module.solve(problem, time_limit_seconds=0.1)
    with pytest.raises(ValueError, match=refusal):
        module.calculate_score(twice())
    with pytest.raises(ValueError, match=refusal):
        module.constraint_costs(twice())
    with pytest.raises(ValueError, match=refusal):
        module.explain_placements(twice())
    place = _a_place_to_ask_about(use_case)
    with pytest.raises(ValueError, match=refusal):
        module.recommend_placements(twice(), place)


@pytest.mark.parametrize(("use_case", "name"), sorted(BY_POSITION))
def test_the_compiled_problem_takes_a_code_twice_where_it_refers_by_position(use_case, name):
    module = use_case_module(use_case)
    problem = _with_one_key_twice(use_case, name, LISTS[use_case][name])
    module.calculate_score(REBUILT.get(use_case, lambda made: made)(problem))


@pytest.mark.parametrize(
    ("use_case", "name", "key", "what"),
    [
        ("conference_scheduling", "talks", "code", "talk"),
        ("employee_scheduling", "employees", "name", "employee"),
        ("tournament_scheduling", "teams", "name", "team"),
        ("tournament_scheduling", "team_assignments", "id", "team assignment"),
    ],
)
def test_a_list_named_by_another_field_refuses_it_twice(use_case, name, key, what):
    """A talk is named by its code, an employee and a tournament's team by its name and a team
    assignment by its number in every result: the message says so in the words of an id."""
    module = use_case_module(use_case)
    problem = _with_one_key_twice(use_case, name, key)
    assert problem is not None
    shared = getattr(getattr(problem, name)[0], key)
    refusal = re.escape(f"{what} {key} '{shared}' is used more than once: every {what} needs its own {key}")
    with pytest.raises(ValueError, match=refusal):
        module.solve(problem, time_limit_seconds=0.1)
    with pytest.raises(ValueError, match=refusal):
        module.calculate_score(_with_one_key_twice(use_case, name, key))


@pytest.mark.parametrize(("use_case", "name"), [(use_case, name) for use_case in MODELS for name in MODELS[use_case]])
def test_a_model_refuses_one_id_twice_when_it_is_validated(use_case, name):
    use_case_module(use_case)
    model = _model_with_one_key_twice(use_case, name)
    with pytest.raises(ValueError, match=MODEL_WORDS):
        type(model).model_validate(model.model_dump())


@pytest.mark.parametrize(
    ("use_case", "name"),
    [(use_case, name) for use_case in MODELS for name in LISTS[use_case] if (use_case, name) not in BY_POSITION],
)
def test_a_model_given_one_id_twice_after_validation_is_refused_before_the_solve(use_case, name):
    """A model's fields stay writable, and `solve` compiles the model as it is then: the compiled
    problem (or the model, where `to_core()` validates again) refuses it, in the words of either.
    Without that the solve ran, and only reading its result back into a model failed."""
    module = use_case_module(use_case)
    with pytest.raises(ValueError, match="more than once|must be unique"):
        module.solve(_model_with_one_key_twice(use_case, name), time_limit_seconds=0.1)


@pytest.mark.parametrize(
    ("name", "key", "what"), [("team_assignments", "id", "team assignment"), ("teams", "name", "team")]
)
def test_a_tournament_model_with_one_id_twice_is_refused_on_a_solve(name, key, what):
    """The tournament model has no check of its own for this: it validates, and the compiled problem
    refuses the solve, of the model and of a request alike."""
    tournament = use_case_module("tournament_scheduling")
    models = tournament.models
    data = models.generate_demo_data().model_dump()
    data[name][1][key] = shared = data[name][0][key]
    refusal = re.escape(f"{what} {key} '{shared}' is used more than once: every {what} needs its own {key}")
    with pytest.raises(ValueError, match=refusal):
        tournament.solve(models.TournamentScheduleModel.model_validate(data), time_limit_seconds=0.1)
    with pytest.raises(ValueError, match=refusal):
        tournament.solve_request(models.TournamentScheduleRequest(model_input=data, time_limit_seconds=0.1))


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
