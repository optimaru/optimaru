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
