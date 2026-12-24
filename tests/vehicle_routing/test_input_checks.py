"""What a plan may not say: large demands are summed in 64 bits, and out-of-range indices and
negative quantities are refused before the solver or a score reads them."""

import pytest

import optimaru.vehicle_routing as vrp
from optimaru.vehicle_routing import models
from optimaru.vehicle_routing.constraints import get_constraints

DAY = 24 * 3600


def _plan(*, demand=1, service=0, capacity=10, location_index=None, durations=None):
    locations = [vrp.Location(37.5, 127.0)] + [vrp.Location(37.5, 127.0 + 0.01 * (i + 1)) for i in range(3)]
    visits = [
        vrp.Visit(f"v{i}", f"v{i}", i + 1 if location_index is None else location_index, demand, 0, DAY, service)
        for i in range(3)
    ]
    vehicle = vrp.Vehicle("A", capacity, 0)
    vehicle.visit_indices = [0, 1, 2]
    return vrp.VehicleRoutePlan("plan", locations, [vehicle], visits, durations)


def _steps(steps=200):
    config = vrp.SolverConfig()
    config.stop.step_limit = steps
    return config


def test_a_route_demand_past_32_bits_is_an_overload_on_every_score_path():
    """Three visits of 10^9 on a capacity of 2 * 10^9 are 10^9 over: the full score used to wrap."""
    plan = _plan(demand=10**9, capacity=2 * 10**9)
    assert vrp.calculate_score(plan).hard == -(10**9)
    assert vrp.constraint_costs(plan)["vehicle_capacity_cost"]["costs"][0] == 10**9

    # The search (incremental score) and the reported plan.score agree on a solve from this start.
    config = _steps(1)
    bests = []
    config.run.on_new_best = lambda step, score: bests.append(score)
    vrp.Solver(config).solve(plan)
    assert bests[0].hard == -(10**9)
    reported = plan.score
    recomputed = vrp.calculate_score(plan)
    assert (reported.hard, reported.medium, reported.soft) == (recomputed.hard, recomputed.medium, recomputed.soft)


@pytest.mark.parametrize(
    "field, value",
    [("capacity", -1), ("capacities", [5, -1])],
)
def test_the_vehicle_model_refuses_negative_capacities(field, value):
    with pytest.raises(ValueError, match="greater than or equal to 0"):
        models.VehicleModel(id="V", start_depot="D", **{"capacity": 5, field: value})


@pytest.mark.parametrize(
    "field, value",
    [("demand", -1), ("demands", [1, -1]), ("service_duration", -60), ("unassigned_penalty_minutes", -2)],
)
def test_the_visit_model_refuses_negative_quantities(field, value):
    with pytest.raises(ValueError, match="greater than or equal to"):
        models.VisitModel(id="A", location=(0.0, 0.0), **{field: value})


def test_zero_quantities_stay_valid():
    models.VehicleModel(id="V", start_depot="D", capacity=0, capacities=[0])
    models.VisitModel(id="A", location=(0.0, 0.0), demand=0, demands=[0], service_duration=0)


@pytest.mark.parametrize(
    "kwargs, message",
    [
        ({"service": -60}, "service_duration -60 is below 0"),
        ({"demand": -1}, "a demand is below 0"),
        ({"capacity": -1}, "a capacity is below 0"),
        ({"location_index": 4}, "location_index 4 is out of range 0..3"),
        ({"location_index": -1}, "location_index -1 is out of range 0..3"),
        (
            {"durations": [[[0, 1, 1, 1], [1, 0, -1, 1], [1, 1, 0, 1], [1, 1, 1, 0]]]},
            "durations values must be non-negative",
        ),
    ],
)
def test_the_compiled_plan_refuses_bad_quantities_and_locations(kwargs, message):
    with pytest.raises(ValueError, match=message):
        _plan(**kwargs)


def _reassigned(change):
    """A valid plan whose vehicles are replaced after the constructor's checks."""
    plan = _plan()
    vehicles = plan.vehicles
    change(vehicles[0])
    plan.vehicles = vehicles
    return plan


@pytest.mark.parametrize(
    "change, message",
    [
        (lambda v: setattr(v, "start_location_index", 99), "depot location index is out of range"),
        (lambda v: setattr(v, "end_location_index", 99), "depot location index is out of range"),
        (lambda v: setattr(v, "profile_index", 3), "profile_index 3 is not one of the 1 profiles"),
        (lambda v: setattr(v, "visit_indices", [0, 7]), "holds visit index 7, out of range 0..2"),
        (lambda v: setattr(v, "capacity", -5), "a capacity is below 0"),
    ],
)
def test_vehicles_assigned_after_construction_are_checked_at_every_entry(change, message):
    """`plan.vehicles` is writable, so the constructor's checks are not enough: these were read out of bounds."""
    for entry in (
        vrp.calculate_score,
        vrp.constraint_costs,
        vrp.explain_placements,
        lambda plan: vrp.recommend_placements(plan, "v0"),
        lambda plan: vrp.Solver(_steps()).solve(plan),
        lambda plan: vrp.Solver(_steps()).solve_with_constraints(plan, get_constraints()),
        lambda plan: vrp.solve(plan, config=_steps()),
    ):
        with pytest.raises(ValueError, match=message):
            entry(_reassigned(change))


def test_a_pool_index_out_of_range_is_refused():
    plan = _plan()
    plan.unassigned_visit_indices = [5]
    with pytest.raises(ValueError, match="the unassigned pool holds visit index 5"):
        vrp.constraint_costs(plan)


def test_a_valid_plan_still_solves_after_its_vehicles_are_assigned():
    plan = _reassigned(lambda v: setattr(v, "visit_indices", [2, 1, 0]))
    vrp.Solver(_steps()).solve(plan)
    assert plan.score.is_feasible()
    assert sorted(plan.routes()["A"] + plan.unassigned_visit_ids()) == ["v0", "v1", "v2"]


@pytest.mark.parametrize(
    "call", [lambda plan: vrp.solve(plan, config=_steps(1)), vrp.calculate_score, vrp.explain_placements]
)
def test_two_vehicles_with_one_id_are_refused(call):
    """`routes()` is keyed by vehicle id: two vehicles named alike used to fold into one entry, losing a route."""
    plan = _plan()
    plan.vehicles = [vrp.Vehicle("A", 10, 0), vrp.Vehicle("A", 10, 0)]
    with pytest.raises(ValueError, match="vehicle id 'A' is used more than once"):
        call(plan)


def test_a_plan_with_two_visits_of_one_id_is_refused_when_it_is_made():
    locations = [vrp.Location(37.5, 127.0), vrp.Location(37.5, 127.01)]
    visits = [vrp.Visit("v0", "first", 1, 1, 0, DAY, 0), vrp.Visit("v0", "second", 1, 1, 0, DAY, 0)]
    with pytest.raises(ValueError, match="visit id 'v0' is used more than once"):
        vrp.VehicleRoutePlan("plan", locations, [vrp.Vehicle("A", 10, 0)], visits)


def test_unassigned_reasons_names_the_hard_constraint_in_the_way():
    locations = [vrp.Location(37.5, 127.0)] + [vrp.Location(37.5, 127.0 + 0.01 * (i + 1)) for i in range(3)]
    visits = [
        vrp.Visit("heavy", "heavy", 1, 5, 0, DAY, 60),  # more than the vehicle carries
        vrp.Visit("early", "early", 2, 1, 0, 3600, 60),  # closed before the vehicle leaves
        vrp.Visit("fine", "fine", 3, 1, 0, DAY, 60),
    ]
    plan = vrp.VehicleRoutePlan("plan", locations, [vrp.Vehicle("A", 2, 0, departure_time=12 * 3600)], visits)
    vrp.solve(plan, config=_steps())
    assert plan.routes() == {"A": ["fine"]}
    assert vrp.unassigned_reasons(plan) == {"heavy": ["vehicle_capacity_cost"], "early": ["max_end_time_cost"]}

    # Nothing in the way: a visit that fits and is not routed yet has no hard reason.
    plan = vrp.VehicleRoutePlan("plan", locations, [vrp.Vehicle("A", 2, 0)], visits[2:])
    assert vrp.unassigned_reasons(plan) == {"fine": []}
    vrp.solve(plan, config=_steps())
    assert vrp.unassigned_reasons(plan) == {}


def test_unassigned_reasons_says_how_to_build_the_plan_when_given_a_model():
    from optimaru.vehicle_routing import models

    problem = models.RoutingInput(
        depots=[models.DepotModel(id="depot", location=(37.5, 127.0))],
        vehicles=[models.VehicleModel(id="V", capacity=1, start_depot="depot")],
        visits=[models.VisitModel(id="heavy", location=(37.5, 127.01), demand=2, max_end_time=DAY)],
    )
    solution = vrp.solve(problem, config=_steps())
    for model in (problem, solution):
        with pytest.raises(TypeError, match=rf"not a {type(model).__name__}: .*to_plan"):
            vrp.unassigned_reasons(model)
    request = vrp.with_initial_solution(models.RoutePlanRequest(model_input=problem), solution)
    assert vrp.unassigned_reasons(models.to_plan(request.model_input)) == {"heavy": ["vehicle_capacity_cost"]}


def test_unassigned_reasons_tells_no_place_at_all_from_nothing_in_the_way():
    locations = [vrp.Location(37.5, 127.0), vrp.Location(37.5, 127.01)]
    plan = vrp.VehicleRoutePlan("plan", locations, [], [vrp.Visit("a", "a", 1, 1, 0, DAY, 0)])
    assert vrp.unassigned_reasons(plan) == {"a": None}


def test_unassigned_reasons_lists_the_larger_breach_first_and_names_a_rule_picked_on_medium():
    from optimaru.vehicle_routing.constraints import MaxEndTimeCost, UnassignedVisitsCost, VehicleCapacityCost

    locations = [vrp.Location(37.5, 127.0), vrp.Location(37.5, 127.01)]
    # Too heavy by 4 and, with a vehicle that leaves at noon, hours late: two hard reasons.
    visit = vrp.Visit("both", "both", 1, 5, 0, 3600, 60)
    plan = vrp.VehicleRoutePlan("plan", locations, [vrp.Vehicle("A", 1, 0, departure_time=12 * 3600)], [visit])
    assert vrp.unassigned_reasons(plan) == {"both": ["max_end_time_cost", "vehicle_capacity_cost"]}

    picks = [VehicleCapacityCost(level="medium"), MaxEndTimeCost(), UnassignedVisitsCost()]
    assert vrp.unassigned_reasons(plan, picks) == {"both": ["max_end_time_cost", "vehicle_capacity_cost"]}
    assert vrp.unassigned_reasons(plan, picks[:1] + picks[2:]) == {"both": ["vehicle_capacity_cost"]}
