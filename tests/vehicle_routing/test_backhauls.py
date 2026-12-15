"""Backhauls (`backhaul`): visits that collect a load and carry it to the end of the trip, and
rear-loaded vehicles (`backhauls_last`) that serve them after every delivery of the trip."""

import random

import pytest
from pydantic import ValidationError

import optimaru.vehicle_routing as vrp
from optimaru.vehicle_routing.constraints import (
    BackhaulOrderCost,
    TravelTimeCost,
    UnassignedVisitsCost,
    VehicleCapacityCost,
)
from optimaru.vehicle_routing.models import (
    DepotModel,
    RoutePlanRequest,
    RoutingInput,
    VehicleModel,
    VisitModel,
    solve_request,
)

# Places on one line, 100 s of driving per step: the depot D (and its reload stop) at 0.
POSITION = {"D": 0, "R1": 0, "A": 1, "B": 2, "C": 3, "E": 4, "P": 1, "Q": 3}


def line(vehicles, visits) -> RoutingInput:
    places = ["D", *(v.id for v in visits)]
    durations = {a: {b: 100 * abs(POSITION[a] - POSITION[b]) for b in places} for a in places}
    return RoutingInput(
        depots=[DepotModel(id="D", location=(0.0, 0.0))],
        vehicles=vehicles,
        visits=visits,
        profiles={"default": {"durations": durations}},
    )


def visit(visit_id, **fields) -> VisitModel:
    return VisitModel(id=visit_id, location=(0.0, 0.001 * POSITION[visit_id]), service_duration=60, **fields)


def routed(model_input, *routes):
    plan = vrp.models.to_plan(model_input)
    index = {v.id: i for i, v in enumerate(model_input.visits)}
    for vehicle, route in zip(plan.vehicles, routes):
        vehicle.visit_indices = [index[visit_id] for visit_id in route]
    return plan


def cost(plan, name):
    return vrp.constraint_costs(plan)[name]["costs"][0]


def test_a_backhaul_load_rides_from_its_visit_to_the_end_of_the_trip():
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D", end_depot="D")],
        [visit("A", demand=6), visit("B", demand=4), visit("C", demand=6, backhaul=True)],
    )
    # Leaves with 10 (A and B), drops both, collects 6: never over 10.
    assert cost(routed(model_input, ["A", "B", "C"]), "vehicle_capacity_cost") == 0
    # C first: 10 + 6 on board until A is dropped.
    assert cost(routed(model_input, ["C", "A", "B"]), "vehicle_capacity_cost") == 6
    # Summed demand would be 16; the peak is what counts.
    assert vrp.calculate_score(routed(model_input, ["A", "B", "C"])).hard == 0


def test_a_reload_stop_unloads_what_the_backhauls_collected():
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D", end_depot="D")],
        [
            visit("A", demand=6),
            visit("C", demand=8, backhaul=True),
            visit("B", demand=6),
            visit("R1", demand=0, reload=True),
        ],
    )
    # A, C (8 collected), back to D: unloaded; B goes out on the second trip.
    assert cost(routed(model_input, ["A", "C", "R1", "B"]), "vehicle_capacity_cost") == 0
    # In one trip: leaves with 12, drops A (6), collects C (14), drops B (8): four over.
    assert cost(routed(model_input, ["A", "C", "B"]), "vehicle_capacity_cost") == 4


def test_a_rear_loaded_vehicle_serves_its_backhauls_last():
    vehicles = [VehicleModel(id="V", capacity=20, start_depot="D", end_depot="D", backhauls_last=True)]
    visits = [visit("A", demand=2), visit("B", demand=2, backhaul=True), visit("C", demand=2), visit("E", demand=0)]
    model_input = line(vehicles, visits)
    # B before A and C: two pairs; E has nothing to unload.
    assert cost(routed(model_input, ["B", "A", "E", "C"]), "backhaul_order_cost") == 2
    assert cost(routed(model_input, ["A", "B", "E", "C"]), "backhaul_order_cost") == 1
    assert cost(routed(model_input, ["A", "C", "B", "E"]), "backhaul_order_cost") == 0
    # A side-opening vehicle mixes them.
    side = line([VehicleModel(id="V", capacity=20, start_depot="D", end_depot="D")], visits)
    assert cost(routed(side, ["B", "A", "E", "C"]), "backhaul_order_cost") == 0


def test_a_pickup_and_delivery_order_may_go_anywhere_on_a_rear_loaded_vehicle():
    model_input = line(
        [VehicleModel(id="V", capacity=20, start_depot="D", backhauls_last=True)],
        [
            visit("B", demand=2, backhaul=True),
            visit("P", demand=0, group="PQ"),
            visit("Q", demand=3, group="PQ", after=["P"], picked_up_at="P"),
        ],
    )
    assert cost(routed(model_input, ["B", "P", "Q"]), "backhaul_order_cost") == 0


def test_the_solver_puts_the_backhauls_last_on_a_rear_loaded_fleet():
    # A VRP with backhauls: 30 customers around one depot, a third of them collections.
    rng = random.Random(5)
    visits = [
        VisitModel(
            id=f"c{k}",
            location=(37.5 + rng.uniform(-0.05, 0.05), 127.0 + rng.uniform(-0.05, 0.05)),
            demand=rng.randint(1, 4),
            service_duration=300,
            backhaul=k % 3 == 0,
        )
        for k in range(30)
    ]
    vehicles = [
        VehicleModel(id=f"v{k}", capacity=25, start_depot="D", end_depot="D", backhauls_last=True) for k in range(4)
    ]
    model_input = RoutingInput(depots=[DepotModel(id="D", location=(37.5, 127.0))], vehicles=vehicles, visits=visits)
    solution = solve_request(RoutePlanRequest(model_input=model_input, time_limit_seconds=1, random_seed=3))
    assert solution.feasible and not solution.unassigned
    backhaul = {v.id: v.backhaul for v in visits}
    for stops in solution.routes.values():
        kinds = [backhaul[stop.visit_id] for stop in stops]
        assert kinds == sorted(kinds), "every delivery comes before every backhaul"


def test_backhauls_are_refused_with_a_reload_or_a_pickup():
    with pytest.raises(ValidationError, match="backhaul"):
        visit("R1", demand=0, reload=True, backhaul=True)
    with pytest.raises(ValidationError, match="backhaul"):
        line(
            [VehicleModel(id="V", capacity=10, start_depot="D")],
            [
                visit("P", demand=0, group="PQ", backhaul=True),
                visit("Q", demand=3, group="PQ", after=["P"], picked_up_at="P"),
            ],
        )
    with pytest.raises(ValidationError, match="backhaul"):
        line(
            [VehicleModel(id="V", capacity=10, start_depot="D")],
            [
                visit("P", demand=0, group="PQ"),
                visit("Q", demand=3, group="PQ", after=["P"], picked_up_at="P", backhaul=True),
            ],
        )


def test_backhauls_last_asks_for_its_cost():
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D", backhauls_last=True)],
        [visit("A"), visit("B", backhaul=True)],
    )
    request = RoutePlanRequest(model_input=model_input, time_limit_seconds=0.2, random_seed=1)
    with pytest.raises(ValueError, match="backhaul_order_cost"):
        solve_request(request, constraints=[VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost()])
    solution = solve_request(
        request, constraints=[VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(), BackhaulOrderCost()]
    )
    assert [stop.visit_id for stop in solution.routes["V"]] == ["A", "B"]


def test_a_backhaul_asks_for_a_capacity_cost():
    model_input = line([VehicleModel(id="V", capacity=10, start_depot="D")], [visit("A"), visit("B", backhaul=True)])
    request = RoutePlanRequest(model_input=model_input, time_limit_seconds=0.2, random_seed=1)
    with pytest.raises(ValueError, match="backhaul"):
        solve_request(request, constraints=[UnassignedVisitsCost(), TravelTimeCost()])
