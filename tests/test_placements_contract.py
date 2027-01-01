"""The contract docs/explaining.md states."""

import json

import pytest

import optimaru

from ._build import use_case_module
from ._problems import levels_of, small_problem
from ._settings import step_limited

# The packages whose functions also take their pydantic model (optimaru._placements.wrap).
TAKES_THE_MODEL = {
    "assembly_line_balancing",
    "knapsack",
    "max_cut",
    "quadratic_assignment",
    "semiconductor_scheduling",
}

SEQUENCE = {
    "container_loading",
    "food_packaging",
    "order_picking",
    "pickup_delivery",
    "task_assigning",
    "vehicle_routing",
}

UNSUPPORTED = {"semiconductor_scheduling"}


def _solved(use_case):
    """The small problem solved briefly, as the object the package's functions take."""
    module = use_case_module(use_case)
    solved = module.solve(small_problem(use_case), config=step_limited(module, 500), random_seed=7)
    if use_case not in TAKES_THE_MODEL and hasattr(solved, "to_core"):
        solved = solved.to_core()
    return module, solved


def _levels(change):
    return tuple(change)


def _plain(rows):
    """Rows with each score as its levels (a compiled Score has no ==)."""
    return [{**row, "score": levels_of(row["score"])} for row in rows]


def _snapshot(module, problem):
    return module.constraint_costs(problem), levels_of(module.calculate_score(problem))


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_every_use_case_exports_both_functions(use_case):
    module = use_case_module(use_case)
    assert {"recommend_placements", "explain_placements"} <= set(module.__all__)
    assert callable(module.recommend_placements) and callable(module.explain_placements)


@pytest.mark.parametrize("use_case", sorted(UNSUPPORTED))
def test_a_use_case_without_places_refuses_both(use_case):
    module, problem = _solved(use_case)
    with pytest.raises(NotImplementedError):
        module.explain_placements(problem)
    with pytest.raises(NotImplementedError):
        module.recommend_placements(problem, 0)


@pytest.mark.parametrize("use_case", sorted(set(optimaru.__all__) - UNSUPPORTED))
def test_explain_and_recommend_agree_and_change_nothing(use_case):
    module, problem = _solved(use_case)
    before = _snapshot(module, problem)
    explained = module.explain_placements(problem)
    assert set(explained) == {"score", "change", "placed", "unplaced", "skipped"}
    assert explained["change"] == ("unassign" if use_case in SEQUENCE else "reassign")
    assert levels_of(explained["score"]) == pytest.approx(before[1])
    rows = explained["placed"] + explained["unplaced"]
    assert rows, "the small problem places something"
    ids = [row["id"] for row in rows] + [row["id"] for row in explained["skipped"]]
    assert len(ids) == len(set(map(repr, ids)))

    # Placed rows: ranked best change first; every change is the row's score minus the current.
    changes = [_levels(row["score_change"]) for row in explained["placed"] if row["score"] is not None]
    assert changes == sorted(changes, reverse=True)
    for row in rows:
        if row["score"] is None:
            continue
        expected = tuple(a - b for a, b in zip(levels_of(row["score"]), before[1], strict=True))
        assert tuple(row["score_change"]) == pytest.approx(expected)
        for entry in row["constraints"]:
            assert set(entry) == {"name", "label", "level", "before", "after", "change"}
            assert entry["change"] == pytest.approx(entry["after"] - entry["before"])
    for row in explained["unplaced"]:
        assert set(row["blocked_by"]) <= {entry["name"] for entry in row["constraints"]}

    # recommend: best first, at most `top`, and a placed target's own place is among the
    # rows at a change of zero, scored as calculate_score scores the problem.
    target = rows[0]["id"]
    every = module.recommend_placements(problem, target, top=100_000)
    assert every
    scores = [_levels(row["score_change"]) for row in every]
    assert scores == sorted(scores, reverse=True)
    assert _plain(module.recommend_placements(problem, target, top=2)) == _plain(every[:2])
    if explained["placed"] and target == explained["placed"][0]["id"]:
        here = [row for row in every if not any(row["score_change"])]
        assert here and levels_of(here[0]["score"]) == pytest.approx(before[1])
    else:
        best = explained["unplaced"][0]
        assert levels_of(every[0]["score"]) == pytest.approx(levels_of(best["score"]))

    with pytest.raises(ValueError, match="no .* with id"):
        module.recommend_placements(problem, object())
    with pytest.raises(ValueError, match="top"):
        module.recommend_placements(problem, target, top=0)
    assert _snapshot(module, problem) == before


@pytest.mark.parametrize(
    ("use_case", "name"), [("knapsack", "selected_value_cost"), ("vehicle_routing", "travel_time_cost")]
)
def test_the_picks_are_scored(use_case, name):
    """``constraints=`` scores the picks: a selection of one constraint reports only it."""
    module, problem = _solved(use_case)
    assert name in module.list_constraints()
    picks = [spec for spec in module.constraints.get_constraints() if spec.name == name]
    explained = module.explain_placements(problem, constraints=picks)
    for row in explained["placed"] + explained["unplaced"]:
        assert {entry["name"] for entry in row["constraints"]} <= {name}


# Parity: the recommended score is the score of the solution with that placement applied


def test_vehicle_routing_parity_with_calculate_score():
    vrp = use_case_module("vehicle_routing")
    plan = small_problem("vehicle_routing")
    vrp.solve(plan, config=step_limited(vrp, 500), random_seed=7)
    vehicle_index = {vehicle.id: i for i, vehicle in enumerate(plan.vehicles)}
    for visit_index, visit in enumerate(plan.visits):
        for row in vrp.recommend_placements(plan, visit.id, top=4):
            moved = small_problem("vehicle_routing")
            routes = [[i for i in vehicle.visit_indices if i != visit_index] for vehicle in plan.vehicles]
            routes[vehicle_index[row["list"]]].insert(row["positions"][0], visit_index)
            vehicles = moved.vehicles
            for vehicle, route in zip(vehicles, routes, strict=True):
                vehicle.visit_indices = route
            moved.vehicles = vehicles
            assert levels_of(vrp.calculate_score(moved)) == levels_of(row["score"])


def test_knapsack_parity_with_calculate_score():
    knapsack = use_case_module("knapsack")
    model = knapsack.solve(small_problem("knapsack"), config=step_limited(knapsack, 500), random_seed=7)
    for item in model.items:
        for row in knapsack.recommend_placements(model, item.id, top=2):
            flipped = model.model_copy(deep=True)
            next(i for i in flipped.items if i.id == item.id).selected = row["value"]
            assert levels_of(knapsack.calculate_score(flipped)) == levels_of(row["score"])


def test_employee_scheduling_parity_with_calculate_score():
    es = use_case_module("employee_scheduling")
    schedule = small_problem("employee_scheduling")
    es.solve(schedule, config=step_limited(es, 500), random_seed=7)
    employee = {e.name: i for i, e in enumerate(schedule.employees)}
    for index, shift in enumerate(schedule.shifts[:12]):
        for row in es.recommend_placements(schedule, shift.id, top=3):
            shifts = schedule.shifts
            shifts[index].employee_index = employee[row["value"]]
            moved = es.EmployeeSchedule(schedule.employees, shifts)
            assert levels_of(es.calculate_score(moved)) == levels_of(row["score"])


def test_an_unselected_item_is_unplaced():
    knapsack = use_case_module("knapsack")
    model = knapsack.solve(small_problem("knapsack"), config=step_limited(knapsack, 500), random_seed=7)
    explained = knapsack.explain_placements(model)
    selected = {item.id for item in model.items if item.selected}
    assert {row["id"] for row in explained["placed"]} == selected
    assert {row["id"] for row in explained["unplaced"]} == {item.id for item in model.items} - selected
    assert all(row["best"]["value"] is True for row in explained["unplaced"])
    assert all(row["alternative"] is False for row in explained["placed"])


def test_max_cut_names_a_vertex_by_its_id():
    max_cut = use_case_module("max_cut")
    _, problem = _solved("max_cut")
    vertex = problem.vertex_ids[0]
    rows = max_cut.recommend_placements(problem, vertex, top=2)
    assert {row["value"] for row in rows} == {0, 1}
    explained = max_cut.explain_placements(problem)
    ids = {row["id"] for key in ("placed", "unplaced", "skipped") for row in explained[key]}
    assert vertex in ids


def test_project_job_scheduling_ranks_each_mode_and_delay_once():
    pjs = use_case_module("project_job_scheduling")
    _, schedule = _solved("project_job_scheduling")
    for allocation in schedule.allocations:
        rows = pjs.recommend_placements(schedule, allocation.id, top=100_000)
        values = [row["value"] for row in rows]
        assert len(values) == len(set(values))


def test_a_reload_stop_is_skipped_and_refused():
    from .vehicle_routing.test_reloads import line, reload, routed, visit

    vrp = use_case_module("vehicle_routing")
    model_input = line(
        [vrp.models.VehicleModel(id="V", capacity=10, start_depot="D", end_depot="D")],
        [visit("A", demand=6), visit("B", demand=6), reload("R1")],
    )
    plan = routed(model_input, ["A", "R1", "B"])
    explained = vrp.explain_placements(plan)
    assert [row["id"] for row in explained["skipped"]] == ["R1"]
    assert {row["id"] for row in explained["placed"]} == {"A", "B"}
    with pytest.raises(ValueError, match="reload stop"):
        vrp.recommend_placements(plan, "R1")


def test_pickup_delivery_places_a_request_as_a_pair():
    pdp = use_case_module("pickup_delivery")
    plan = small_problem("pickup_delivery")
    pdp.solve(plan, config=step_limited(pdp, 500), random_seed=7)
    explained = pdp.explain_placements(plan)
    request = plan.deliveries[0].id
    rows = pdp.recommend_placements(plan, request, top=50)
    assert all(len(row["positions"]) == 2 and row["positions"][0] < row["positions"][1] for row in rows)
    assert request in {row["id"] for row in explained["placed"] + explained["unplaced"]}


# The request layer


def test_vehicle_routing_request_helpers_answer_in_json():
    vrp = use_case_module("vehicle_routing")
    from .vehicle_routing.test_initial_solution import problem

    request = problem(time_limit_seconds=30)
    solution = vrp.solve_request(request)
    seeded = vrp.models.with_initial_solution(request, solution)
    rows = vrp.recommend_request(seeded, "a", top=3)
    json.dumps(rows)
    assert rows[0]["score_change"] == [0, 0, 0]  # nothing beats where the solve put it
    assert rows[0]["score"] == solution.score
    explained = vrp.explain_request(seeded)
    json.dumps(explained)
    assert explained["score"] == solution.score
    assert {row["id"] for row in explained["placed"]} == {"a", "b", "c", "d", "e", "f"}

    # A visit left out of the routes is unplaced: its best place and what is in the way.
    seeded.model_input.vehicles[0].initial_route = [
        visit for visit in seeded.model_input.vehicles[0].initial_route if visit != "a"
    ]
    seeded.model_input.vehicles[1].initial_route = [
        visit for visit in seeded.model_input.vehicles[1].initial_route if visit != "a"
    ]
    unplaced = vrp.explain_request(seeded)["unplaced"]
    assert [row["id"] for row in unplaced] == ["a"]
    assert unplaced[0]["best"]["list"] in {"v", "w"}


def test_employee_scheduling_request_helpers_answer_in_json():
    es = use_case_module("employee_scheduling")
    from .employee_scheduling.test_models import _small_input

    request = es.models.ScheduleRequest(
        model_input=_small_input(),
        settings=es.models.SolverSettings(random_seed=7),
        solver_parameters={"stop": {"step_limit": 500}},
    )
    solution = es.solve_request(request)
    seeded = es.models.with_initial_solution(request, solution)
    rows = es.recommend_request(seeded, "Shift 1", top=3)
    json.dumps(rows)
    assert [row["value"] for row in rows] and {row["value"] for row in rows} <= {"Worker 01", "Worker 02"}
    assert rows[0]["score_change"][0] >= 0
    explained = es.explain_request(seeded)
    json.dumps(explained)
    assert explained["score"] == str(es.calculate_score(es.models.to_schedule(seeded.model_input)))
    assert explained["score"].startswith(f"{solution.score_hard}hard/")
    assert {row["id"] for row in explained["placed"]} == {"Shift 0", "Shift 1", "Shift 2", "Shift 3"}
    assert all(row["alternative"] in {"Worker 01", "Worker 02"} for row in explained["placed"])
