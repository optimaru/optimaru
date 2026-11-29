"""Loads picked up on the route (`picked_up_at`): pickup-and-delivery orders beside depot deliveries."""

import pytest

import optimaru.vehicle_routing as vrp
from optimaru.vehicle_routing.constraints import get_constraints
from optimaru.vehicle_routing.models import (
    BreakModel,
    DepotModel,
    RoutePlanRequest,
    RoutingInput,
    VehicleModel,
    VisitModel,
    solve_request,
)

from .._picks import without

# 100 s of driving per index step on one line: depot D at 0, then the visits in this order.
IDS = ["D", "P", "A", "Q", "B", "R", "S"]
DURATIONS = {a: {b: 100 * abs(i - j) for j, b in enumerate(IDS)} for i, a in enumerate(IDS)}


def line(vehicles, visits) -> RoutingInput:
    places = {"D", *(v.id for v in visits)}
    durations = {a: {b: s for b, s in row.items() if b in places} for a, row in DURATIONS.items() if a in places}
    return RoutingInput(
        depots=[DepotModel(id="D", location=(0.0, 0.0))],
        vehicles=vehicles,
        visits=visits,
        profiles={"default": {"durations": durations}},
    )


def visit(visit_id, **fields) -> VisitModel:
    return VisitModel(id=visit_id, location=(0.0, 0.001 * IDS.index(visit_id)), service_duration=60, **fields)


def order(pickup, dropoff, demand, **dropoff_fields) -> list[VisitModel]:
    """A pickup-and-delivery order: picked up at `pickup`, delivered at `dropoff`."""
    group = f"{pickup}{dropoff}"
    return [
        visit(pickup, demand=0, group=group),
        visit(dropoff, demand=demand, group=group, after=[pickup], picked_up_at=pickup, **dropoff_fields),
    ]


def routed(model_input, *routes):
    """The compiled plan with the vehicles' routes set to `routes` (visit ids)."""
    plan = vrp.models.to_plan(model_input)
    index = {v.id: i for i, v in enumerate(model_input.visits)}
    for vehicle, route in zip(plan.vehicles, routes):
        vehicle.visit_indices = [index[visit_id] for visit_id in route]
    return plan


def solve(model_input, constraints=None, seconds=0.5, **settings):
    request = RoutePlanRequest(model_input=model_input, time_limit_seconds=seconds, random_seed=1, **settings)
    return solve_request(request, constraints=constraints)


def test_the_load_rises_at_the_pickup_and_falls_at_the_delivery():
    # Capacity 10: A (5) leaves the depot on board; the order (6) rides from P to Q.
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D")], [visit("A", demand=5), *order("P", "Q", 6)]
    )
    # P first: 5 + 6 on board between P and A, one over.
    plan = routed(model_input, ["P", "A", "Q"])
    assert vrp.constraint_costs(plan)["vehicle_capacity_cost"]["costs"][0] == 1
    assert vrp.calculate_score(plan).hard == -1
    # A first: 5, then 0, then 6.
    plan = routed(model_input, ["A", "P", "Q"])
    assert vrp.constraint_costs(plan)["vehicle_capacity_cost"]["costs"][0] == 0
    assert vrp.calculate_score(plan).hard == 0


def test_the_summed_demand_still_holds_without_pickups():
    # The same route with the order loaded at the depot: 11 summed, one over wherever P goes.
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D")],
        [visit("A", demand=5), visit("P", demand=0, group="g"), visit("Q", demand=6, group="g", after=["P"])],
    )
    plan = routed(model_input, ["A", "P", "Q"])
    assert vrp.constraint_costs(plan)["vehicle_capacity_cost"]["costs"][0] == 1


def test_the_solver_delivers_first_to_make_room():
    # P is nearer than A, but picking it up first would carry 16 in a vehicle of 10.
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D")], [visit("A", demand=8), *order("P", "Q", 8)]
    )
    solution = solve(model_input, full_assert=True)
    assert solution.feasible and not solution.unassigned
    assert [stop.visit_id for stop in solution.routes["V"]] == ["A", "P", "Q"]


def test_peak_loads_in_every_dimension():
    model_input = line(
        [VehicleModel(id="V", capacity=10, capacities=[100], start_depot="D")],
        [visit("A", demands=[70]), *order("P", "Q", 0, demands=[50])],
    )
    assert vrp.constraint_costs(routed(model_input, ["P", "A", "Q"]))["vehicle_capacities_cost"]["costs"][0] == 20
    assert vrp.constraint_costs(routed(model_input, ["A", "P", "Q"]))["vehicle_capacities_cost"]["costs"][0] == 0
    assert vrp.constraint_costs(routed(model_input, ["A", "P", "Q"]))["vehicle_capacity_cost"]["costs"][0] == 0


def test_a_split_or_reversed_order_counts_as_loaded_at_the_depot():
    model_input = line(
        [VehicleModel(id=v, capacity=10, start_depot="D") for v in ("V", "W")],
        [visit("A", demand=5), *order("P", "Q", 6)],
    )
    # Q without its pickup on the route: 11 from the depot, and the group apart.
    costs = vrp.constraint_costs(routed(model_input, ["A", "Q"], ["P"]))
    assert costs["vehicle_capacity_cost"]["costs"][0] == 1
    assert sum(costs["visit_group_cost"]["costs"]) > 0
    # Q before P: loaded at the depot too, and out of order.
    costs = vrp.constraint_costs(routed(model_input, ["A", "Q", "P"]))
    assert costs["vehicle_capacity_cost"]["costs"][0] == 1
    assert costs["visit_order_cost"]["costs"][0] == 1


def test_several_orders_share_the_vehicle_when_they_do_not_overlap():
    # Three orders of 10 in a vehicle of 10: one at a time on the line, never two on board.
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D", end_depot="D")],
        [*order("P", "A", 10), *order("Q", "B", 10), *order("R", "S", 10)],
    )
    solution = solve(model_input, full_assert=True)
    assert solution.feasible and not solution.unassigned
    assert [stop.visit_id for stop in solution.routes["V"]] == ["P", "A", "Q", "B", "R", "S"]


def test_mixed_with_breaks_dimensions_and_two_vehicles_with_full_assert():
    vehicles = [
        VehicleModel(
            id=v,
            capacity=10,
            capacities=[100],
            start_depot="D",
            end_depot="D",
            breaks=[BreakModel(earliest_start=300, latest_start=900, duration=120)],
        )
        for v in ("V1", "V2")
    ]
    visits = [
        visit("A", demand=6, demands=[40]),
        visit("B", demand=4, demands=[60]),
        *order("P", "Q", 7, demands=[70]),
        *order("R", "S", 3, demands=[30], time_windows=[(0, 400), (900, 4000)]),
    ]
    model_input = line(vehicles, visits)
    solution = solve(model_input, seconds=1.0, full_assert=True)
    assert solution.feasible and not solution.unassigned
    for stops in solution.routes.values():
        ids = [stop.visit_id for stop in stops]
        for pickup, dropoff in (("P", "Q"), ("R", "S")):
            assert (pickup in ids) == (dropoff in ids)
            if pickup in ids:
                assert ids.index(pickup) < ids.index(dropoff)
    plan = routed(model_input, *([stop.visit_id for stop in solution.routes[v.id]] for v in vehicles))
    assert str(vrp.calculate_score(plan)) == solution.score


def test_picked_up_at_must_be_named_in_after():
    with pytest.raises(ValueError, match="picked_up_at 'P' is not one of the visits in its `after`"):
        line(
            [VehicleModel(id="V", capacity=10, start_depot="D")],
            [visit("P", group="g"), visit("Q", group="g", picked_up_at="P")],
        )


def test_the_compiled_check_refuses_a_pickup_outside_after():
    locations = [vrp.Location(0.0, 0.0), vrp.Location(0.0, 0.001), vrp.Location(0.0, 0.002)]
    visits = [
        vrp.Visit("P", "P", 1, 0, 0, 1000, 60, group_index=0),
        vrp.Visit("Q", "Q", 2, 1, 0, 1000, 60, group_index=0, pickup_visit_index=0),
    ]
    plan = vrp.VehicleRoutePlan("p", locations, [vrp.Vehicle("V", 1, 0)], visits)
    with pytest.raises(ValueError, match="pickupVisitIndex 0 is not one of the visits it comes after"):
        vrp.calculate_score(plan)


def test_picked_up_at_needs_a_capacity_cost():
    model_input = line([VehicleModel(id="V", capacity=10, start_depot="D")], order("P", "Q", 6))
    picks = without(without(get_constraints(), "vehicle_capacity_cost"), "vehicle_capacities_cost")
    with pytest.raises(ValueError, match="visit Q .*sets picked_up_at, but the constraints leave out"):
        solve(model_input, picks, seconds=0)
    solve(model_input, without(get_constraints(), "vehicle_capacities_cost"), seconds=0)


def test_orders_beyond_the_summed_capacity_are_all_routed():
    # Two vehicles of 10, each with depot deliveries of 5 + 5 and four orders of 10: 60 summed
    # per vehicle, never more than 10 on board when every order is delivered before the next.
    visits = [
        VisitModel(id=f"shop{k}", location=(37.5 + 0.01 * k, 127.0), demand=5, service_duration=60) for k in range(4)
    ]
    for k in range(8):
        base = (37.5 + 0.004 * k, 127.02 + 0.01 * (k % 2))
        group = f"o{k}"
        visits += [
            VisitModel(id=f"p{k}", location=base, demand=0, group=group, service_duration=60),
            VisitModel(
                id=f"d{k}",
                location=(base[0] + 0.002, base[1] + 0.002),
                demand=10,
                group=group,
                after=[f"p{k}"],
                picked_up_at=f"p{k}",
                service_duration=60,
            ),
        ]
    model_input = RoutingInput(
        depots=[DepotModel(id="D", location=(37.5, 127.0))],
        vehicles=[VehicleModel(id=v, capacity=10, start_depot="D", end_depot="D") for v in ("V1", "V2")],
        visits=visits,
    )
    solution = solve(model_input, seconds=2.0, full_assert=True)
    assert solution.feasible and not solution.unassigned
