"""Reload stops (`reload`): a vehicle goes back to load again and makes several trips."""

import pytest
from pydantic import ValidationError

import optimaru.vehicle_routing as vrp
from optimaru.vehicle_routing.constraints import (
    MaxEndTimeCost,
    MaxStopsCost,
    TravelTimeCost,
    UnassignedVisitsCost,
    VehicleCapacitiesCost,
    VehicleCapacityCost,
    VehicleFixedCost,
    VisitGroupCost,
    VisitOrderCost,
)
from optimaru.vehicle_routing.models import (
    DepotModel,
    RoutePlanRequest,
    RoutingInput,
    VehicleModel,
    VisitModel,
    solve_request,
)

# Places on one line, 100 s of driving per step: the depot D (and its reload stops) at 0.
POSITION = {"D": 0, "R1": 0, "R2": 0, "A": 1, "B": 2, "C": 3, "E": 4, "P": 1, "Q": 3}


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


def reload(visit_id, **fields) -> VisitModel:
    return visit(visit_id, demand=0, reload=True, **fields)


def routed(model_input, *routes):
    plan = vrp.models.to_plan(model_input)
    index = {v.id: i for i, v in enumerate(model_input.visits)}
    for vehicle, route in zip(plan.vehicles, routes):
        vehicle.visit_indices = [index[visit_id] for visit_id in route]
    return plan


def solve(model_input, constraints=None, seconds=0.5):
    request = RoutePlanRequest(model_input=model_input, time_limit_seconds=seconds, random_seed=1)
    return solve_request(request, constraints=constraints)


def capacity_cost(plan, name="vehicle_capacity_cost"):
    return vrp.constraint_costs(plan)[name]["costs"][0]


def test_a_reload_stop_splits_the_load_into_trips():
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D", end_depot="D")],
        [visit("A", demand=6), visit("B", demand=6), visit("C", demand=3), reload("R1")],
    )
    # One trip: 15 on board, five over.
    assert capacity_cost(routed(model_input, ["A", "B", "C"])) == 5
    # A reload stop after A: 6 on the first trip, 9 on the second.
    plan = routed(model_input, ["A", "R1", "B", "C"])
    assert capacity_cost(plan) == 0
    assert vrp.calculate_score(plan).hard == 0
    # The charge is per trip: after C the second trip carries 12.
    assert capacity_cost(routed(model_input, ["C", "R1", "A", "B"])) == 2


def test_the_extra_dimensions_are_per_trip_too():
    model_input = line(
        [VehicleModel(id="V", capacity=10, capacities=[5], start_depot="D")],
        [visit("A", demand=1, demands=[4]), visit("B", demand=1, demands=[4]), reload("R1")],
    )
    assert capacity_cost(routed(model_input, ["A", "B"]), "vehicle_capacities_cost") == 3
    assert capacity_cost(routed(model_input, ["A", "R1", "B"]), "vehicle_capacities_cost") == 0


def test_a_load_picked_up_on_the_route_rides_on_past_a_reload_stop():
    # The order (6) rides from P to Q; A (5) is loaded at the start, B (5) at the reload stop.
    order = [
        visit("P", demand=0, group="PQ"),
        visit("Q", demand=6, group="PQ", after=["P"], picked_up_at="P"),
    ]
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D")],
        [visit("A", demand=5), visit("B", demand=4), *order, reload("R1")],
    )
    # A, then the reload stop, then B: never over 5.
    assert capacity_cost(routed(model_input, ["A", "R1", "B"])) == 0
    # P before the reload stop: the order (6) is still on board when B's 4 come on.
    assert capacity_cost(routed(model_input, ["A", "P", "R1", "B", "Q"])) == 0
    assert capacity_cost(routed(model_input, ["P", "A", "R1", "B", "Q"])) == 1
    # ... and with B's load and the order on board at once after the reload stop: 4 + 6.
    assert capacity_cost(routed(model_input, ["A", "R1", "P", "B", "Q"])) == 0


def test_a_reload_stop_is_optional_and_not_a_stop():
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D", max_stops=2)],
        [visit("A", demand=1), visit("B", demand=1), reload("R1"), reload("R2", unassigned_penalty_minutes=7)],
    )
    plan = routed(model_input, ["A", "R1", "B"])
    costs = vrp.constraint_costs(plan)
    assert costs["max_stops_cost"]["costs"][0] == 0
    # R2 left off every route costs what it says; R1 would cost nothing.
    assert costs["unassigned_visits_cost"]["costs"][0] == 7
    assert plan.visits[2].unassigned_penalty() == 0


def test_an_unused_reload_stop_is_no_unassigned_visit():
    # R1 closes before any vehicle could reach it, so it stays off every route.
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D", departure_time=3600)],
        [visit("A", demand=5), reload("R1", max_end_time=600)],
    )
    solution = solve(model_input, constraints=[VehicleCapacityCost(), UnassignedVisitsCost(), MaxEndTimeCost()])
    assert [stop.visit_id for stop in solution.routes["V"]] == ["A"]
    assert solution.unassigned == []
    assert solution.score == "0hard/0medium/0soft"


def test_a_reload_stop_carries_no_load_and_rides_alone():
    for fields in ({"demand": 1}, {"demands": [1]}, {"group": "g"}, {"after": ["A"]}):
        with pytest.raises(ValidationError, match="reload stop"):
            visit("R1", reload=True, **({"demand": 0} | fields))
    plan = routed(line([VehicleModel(id="V", capacity=10, start_depot="D")], [visit("A"), reload("R1")]), [])
    plan.visits[1].demand = 3
    with pytest.raises(ValueError, match="reload stop"):
        vrp.calculate_score(plan)


def test_the_metrics_count_trips_and_leave_reload_stops_out_of_the_stops():
    model_input = line(
        [VehicleModel(id=v, capacity=10, start_depot="D", end_depot="D") for v in "VWX"],
        [visit("A", demand=6), visit("B", demand=6), visit("C"), reload("R1"), reload("R2")],
    )
    # V: two trips, and a reload stop at the end that starts none. W: one trip. X: idle.
    plan = routed(model_input, ["A", "R1", "B", "R2"], ["C"], [])
    vrp.calculate_score(plan)
    routes = {
        vehicle.id: [
            vrp.models.VisitStop(visit_id=plan.visits[i].id, arrival_time=plan.visits[i].arrival_time, demand=0)
            for i in vehicle.visit_indices
        ]
        for vehicle in plan.vehicles
    }
    metrics = vrp.models.vehicle_metrics(plan, routes)
    assert (metrics["V"].stops, metrics["V"].trips, metrics["V"].load) == (2, 2, 12)
    assert (metrics["W"].stops, metrics["W"].trips) == (1, 1)
    assert (metrics["X"].stops, metrics["X"].trips) == (0, 0)
    # The reload stops are driven to: D -> A -> D -> B -> D -> D, 100 s each way per step.
    assert metrics["V"].driving_seconds == 100 + 100 + 200 + 200


def test_two_trips_beat_a_second_vehicle_when_vehicles_cost_more_than_driving():
    # Four deliveries of 5 on capacity 10: two vehicles, or one making two trips.
    visits = [visit(v, demand=5) for v in ("A", "B", "C", "E")]
    vehicles = [VehicleModel(id=v, capacity=10, start_depot="D", end_depot="D", fixed_cost=100_000) for v in "VW"]
    picks = [
        VehicleCapacityCost(),
        UnassignedVisitsCost(),
        MaxStopsCost(),
        TravelTimeCost(),
        VehicleFixedCost(),
        VehicleCapacitiesCost(),
        VisitGroupCost(),
        VisitOrderCost(),
    ]
    without = solve(line(vehicles, visits), constraints=picks)
    assert without.feasible and not without.unassigned
    assert sum(1 for stops in without.routes.values() if stops) == 2

    with_reload = solve(line(vehicles, [*visits, reload("R1"), reload("R2")]), constraints=picks)
    assert with_reload.feasible and not with_reload.unassigned
    used = [v for v, stops in with_reload.routes.items() if stops]
    assert len(used) == 1
    assert with_reload.vehicle_metrics[used[0]].trips == 2
    assert with_reload.vehicle_metrics[used[0]].stops == 4
    # A reload stop it does not need, on a route or not, is no unassigned visit.
    assert not with_reload.unassigned


def test_a_reload_stop_asks_for_a_capacity_cost():
    model_input = line([VehicleModel(id="V", capacity=10, start_depot="D")], [visit("A"), reload("R1")])
    with pytest.raises(ValueError, match="reload"):
        solve(model_input, constraints=[UnassignedVisitsCost(), TravelTimeCost()])
