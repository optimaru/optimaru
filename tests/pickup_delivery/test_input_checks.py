"""What leaving a request out costs at least, and the plans that are refused: indices out of
range, and a request required on one vehicle but pinned on another."""

import pytest

import optimaru.pickup_delivery as pdp
from optimaru.pickup_delivery.constraints import get_constraints
from optimaru.pickup_delivery.models import (
    DeliveryModel,
    DepotModel,
    PdpInput,
    PdpRequest,
    StopModel,
    VehicleModel,
    solve_request,
    to_plan,
)


def _deliveries(count=3, service=0):
    return [
        DeliveryModel(
            id=f"r{i}",
            demand=1,
            pickup=StopModel(id=f"p{i}", location=(37.50 + 0.01 * i, 127.00), service_duration=service),
            dropoff=StopModel(id=f"d{i}", location=(37.50 + 0.01 * i, 127.02), service_duration=service),
        )
        for i in range(count)
    ]


def _input(deliveries=None, vehicles=None):
    return PdpInput(
        depots=[DepotModel(id="D", location=(37.5, 127.0))],
        vehicles=vehicles
        or [VehicleModel(id="A", capacity=10, start_depot="D"), VehicleModel(id="B", capacity=10, start_depot="D")],
        deliveries=deliveries or _deliveries(),
    )


def _request(model_input, **solver_parameters):
    return PdpRequest(
        model_input=model_input,
        time_limit_seconds=5,
        random_seed=1,
        solver_parameters=solver_parameters or {"stop": {"step_limit": 3000}},
    )


def _levels(score):
    return (score.hard, score.medium, score.soft)


def _steps(steps=200):
    config = pdp.SolverConfig()
    config.stop.step_limit = steps
    return config


# --- A request left out costs 1 at least ---------------------------------------------------


@pytest.mark.parametrize("service, each", [(0, 1), (29, 1), (30, 1), (60, 2), (600, 20)])
def test_an_unassigned_request_costs_its_service_minutes_and_one_at_least(service, each):
    """Stops default to no service time; such a request used to cost nothing to leave out."""
    plan = to_plan(_input(_deliveries(3, service)))
    assert _levels(pdp.calculate_score(plan)) == (0, -3 * each, 0)
    assert pdp.constraint_costs(plan)["unassigned_requests_cost"]["costs"] == [3 * each]


def test_requests_without_service_time_are_routed_from_a_request_and_from_a_plan():
    """The default request (service 0): leaving everything out no longer beats every route."""
    solution = solve_request(_request(_input()))  # max_stops defaults to 20
    assert solution.unassigned == []
    assert solution.feasible and solution.score.startswith("0hard/0medium/-")

    plan = to_plan(_input())
    pdp.Solver(_steps(3000)).solve(plan)
    assert plan.unassigned_delivery_ids() == []
    assert plan.score.medium == 0 and plan.score.soft < 0
    assert _levels(plan.score) == _levels(pdp.calculate_score(plan))


def test_the_incremental_score_agrees_with_the_full_one_at_the_floor():
    """`full_assert` compares every step's incremental score with a full recompute."""
    for constraints in (None, get_constraints()):
        config = _steps(2000)
        config.run.full_assert = True
        plan = to_plan(_input(_deliveries(6)))
        pdp.solve(plan, config=config, constraints=constraints)
        assert plan.score.medium == 0


def test_scores_of_requests_with_a_minute_of_service_or_more_are_unchanged():
    plan = to_plan(_input(_deliveries(2, 300)))
    assert _levels(pdp.calculate_score(plan)) == (0, -20, 0)  # 2 x (300 + 300) / 60, as before


# --- Required on one vehicle, pinned on another ---------------------------------------------


def _pinned_elsewhere(required, pinned=1):
    deliveries = _deliveries(2, 600)
    deliveries[0] = deliveries[0].model_copy(update={"required_vehicle": required})
    return {
        "depots": [DepotModel(id="D", location=(37.5, 127.0))],
        "vehicles": [
            VehicleModel(id="A", capacity=10, start_depot="D"),
            VehicleModel(id="B", capacity=10, start_depot="D", initial_route=["p0", "d0"], pinned_stops=pinned),
        ],
        "deliveries": deliveries,
    }


def test_a_request_required_on_one_vehicle_and_pinned_on_another_is_refused():
    with pytest.raises(ValueError, match="request r0 must ride vehicle A, but vehicle B pins its stop p0"):
        PdpInput(**_pinned_elsewhere("A"))


def test_a_request_pinned_on_its_required_vehicle_or_not_pinned_is_accepted():
    for model_input in (PdpInput(**_pinned_elsewhere("B")), PdpInput(**_pinned_elsewhere("A", pinned=0))):
        assert solve_request(_request(model_input)).feasible


def test_the_compiled_plan_refuses_it_at_every_solve():
    plan = to_plan(PdpInput(**_pinned_elsewhere("B")))
    deliveries = plan.deliveries
    deliveries[0].required_vehicle_index = 0
    nodes = plan.nodes
    vehicles = plan.vehicles
    bad = pdp.PdpRoutePlan("bad", plan.locations, vehicles, nodes, deliveries)
    for solve in (
        lambda p: pdp.Solver(_steps()).solve(p),
        lambda p: pdp.Solver(_steps()).solve_with_constraints(p, get_constraints()),
    ):
        with pytest.raises(ValueError, match="request r0 must ride vehicle A, but vehicle B pins one of its stops"):
            solve(bad)


# --- Indices out of range ---------------------------------------------------------------------


def _parts():
    plan = to_plan(_input())
    return plan.locations, plan.vehicles, plan.nodes, plan.deliveries


def test_the_compiled_plan_refuses_a_stop_location_out_of_range():
    locations, vehicles, nodes, deliveries = _parts()
    nodes[0].location_index = 99
    with pytest.raises(ValueError, match="stop p0: location_index 99 is out of range 0..6"):
        pdp.PdpRoutePlan("bad", locations, vehicles, nodes, deliveries)


def test_the_compiled_plan_refuses_request_and_stop_indices_out_of_range():
    locations, vehicles, nodes, deliveries = _parts()
    deliveries[0].dropoff_node_index = 99
    with pytest.raises(ValueError, match="request r0: a stop index is out of range 0..5"):
        pdp.PdpRoutePlan("bad", locations, vehicles, nodes, deliveries)
    locations, vehicles, nodes, deliveries = _parts()
    nodes[1].delivery_index = 9
    with pytest.raises(ValueError, match="stop d0: deliveryIndex 9 is out of range 0..2"):
        pdp.PdpRoutePlan("bad", locations, vehicles, nodes, deliveries)


def _reassigned(change):
    """A valid plan whose vehicles are replaced after the constructor's checks."""
    plan = to_plan(_input())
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
        (lambda v: setattr(v, "node_indices", [0, 77]), "holds stop index 77, out of range 0..5"),
        (lambda v: setattr(v, "pinned_node_indices", [77]), "holds stop index 77, out of range 0..5"),
    ],
)
def test_vehicles_assigned_after_construction_are_checked_at_every_entry(change, message):
    """`plan.vehicles` is writable, so the constructor's checks are not enough: these were read out of bounds."""
    for entry in (
        pdp.calculate_score,
        pdp.constraint_costs,
        pdp.explain_placements,
        lambda plan: pdp.recommend_placements(plan, "r0"),
        lambda plan: pdp.Solver(_steps()).solve(plan),
        lambda plan: pdp.Solver(_steps()).solve_with_constraints(plan, get_constraints()),
        lambda plan: pdp.solve(plan, config=_steps()),
    ):
        with pytest.raises(ValueError, match=message):
            entry(_reassigned(change))


def test_a_pool_index_out_of_range_is_refused():
    plan = to_plan(_input())
    plan.unassigned_node_indices = [42]
    with pytest.raises(ValueError, match="the unassigned pool holds stop index 42"):
        pdp.calculate_score(plan)


# --- The defaults ---------------------------------------------------------------------------


def test_the_default_solve_is_the_solve_with_every_constraint_at_its_default():
    vehicles = [
        VehicleModel(id="A", capacity=2, start_depot="D", max_stops=4, max_travel_time=3600, fixed_cost=100.0),
        VehicleModel(id="B", capacity=1, start_depot="D", max_route_duration=600, min_load_ratio=0.5),
    ]
    request = _request(_input(_deliveries(count=6, service=60), vehicles), stop={"step_limit": 2000})
    default, picked = solve_request(request), solve_request(request, constraints=get_constraints())
    assert default.score == picked.score
    assert default.routes == picked.routes


@pytest.mark.parametrize(
    "items, what, shared",
    [("vehicles", "vehicle", "A"), ("deliveries", "request", "r0"), ("nodes", "stop", "p0")],
)
def test_two_vehicles_requests_or_stops_with_one_id_are_refused(items, what, shared):
    """Results are read by id: `routes()` is keyed by vehicle id, a route lists stop ids."""
    plan = to_plan(_input())
    changed = getattr(plan, items)
    changed[1].id = changed[0].id
    if items == "vehicles":  # a copy; requests and stops are the plan's own objects
        plan.vehicles = changed
    assert [item.id for item in getattr(plan, items)][:2] == [shared, shared]
    for call in (
        lambda: pdp.solve(plan, time_limit_seconds=0.1),
        lambda: pdp.calculate_score(plan),
        lambda: pdp.explain_placements(plan),
    ):
        with pytest.raises(ValueError, match=f"{what} id '{shared}' is used more than once"):
            call()


def test_unassigned_reasons_names_the_hard_constraint_in_the_way():
    deliveries = _deliveries(2)
    deliveries[0] = deliveries[0].model_copy(update={"demand": 50})  # more than a vehicle carries
    plan = to_plan(_input(deliveries))
    config = pdp.SolverConfig()
    config.stop.step_limit = 200
    pdp.solve(plan, config=config)
    assert plan.unassigned_delivery_ids() == ["r0"]
    assert pdp.unassigned_reasons(plan) == {"r0": ["vehicle_capacity_cost"]}


def test_unassigned_reasons_is_none_where_there_is_no_place_to_try():
    plan = to_plan(_input(_deliveries(1)))
    plan.vehicles = []
    assert pdp.unassigned_reasons(plan) == {"r0": None}
