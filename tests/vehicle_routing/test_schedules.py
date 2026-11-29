"""Several time windows on a visit, driver breaks and extra capacity dimensions."""

import pytest

import optimaru.vehicle_routing as vrp
from optimaru.vehicle_routing.models import (
    BreakModel,
    DepotModel,
    RoutePlanRequest,
    RoutingInput,
    VehicleModel,
    VisitModel,
    solve_request,
)

HOUR = 3600
# 100 s of driving per index step on one line: depot D at 0, visit k at k + 1.
IDS = ["D", "A", "B", "C", "E"]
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


def solve(model_input, constraints=None, seconds=0.5):
    request = RoutePlanRequest(model_input=model_input, time_limit_seconds=seconds, random_seed=1)
    return solve_request(request, constraints=constraints)


# --- Capacity dimensions -----------------------------------------------------


def test_a_second_dimension_splits_the_load():
    # Two vehicles; the scalar demand fits one of them, the volume does not.
    model_input = line(
        [VehicleModel(id=v, capacity=10, capacities=[100], start_depot="D", end_depot="D") for v in ("V1", "V2")],
        [visit(k, demand=1, demands=[60]) for k in ("A", "B")],
    )
    solution = solve(model_input)
    assert solution.feasible and not solution.unassigned
    assert sorted(len(stops) for stops in solution.routes.values()) == [1, 1]


def test_an_overload_in_a_dimension_is_hard():
    model_input = line(
        [VehicleModel(id="V", capacity=10, capacities=[100, 5], start_depot="D")],
        [visit("A", demands=[60, 4]), visit("B", demands=[60])],
    )
    plan = vrp.models.to_plan(model_input)
    plan.vehicles[0].visit_indices = [0, 1]
    costs = vrp.constraint_costs(plan)
    assert costs["vehicle_capacities_cost"]["costs"][0] == 20  # 120 - 100, and 4 <= 5
    assert vrp.calculate_score(plan).hard == -20


@pytest.mark.parametrize(
    ("vehicles", "visits", "message"),
    [
        ([[1], []], [[]], "every vehicle lists the same dimensions"),
        ([[1], [2]], [[1, 1]], "lists 2 demands, more than the 1 capacities"),
        ([[], []], [[1]], "more than the 0 capacities"),
    ],
)
def test_dimensions_must_agree(vehicles, visits, message):
    with pytest.raises(ValueError, match=message):
        line(
            [VehicleModel(id=f"V{i}", capacity=1, capacities=c, start_depot="D") for i, c in enumerate(vehicles)],
            [visit(k, demands=d) for k, d in zip(("A", "B"), visits)],
        )


# --- Several time windows ------------------------------------------------------


def test_arrival_waits_for_the_next_window():
    # A is reached at 100 and serves for 60 s: [0, 50] is missed, so service waits for 500.
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D")],
        [visit("A", time_windows=[(0, 50), (500, 1000)])],
    )
    solution = solve(model_input)
    assert solution.feasible
    stop = solution.routes["V"][0]
    assert stop.arrival_time == 100
    metrics = solution.vehicle_metrics["V"]
    assert metrics.waiting_seconds == 400 and metrics.end_time == 560


def test_lateness_is_measured_against_the_last_window():
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D", departure_time=2000)],
        [visit("A", time_windows=[(0, 300), (400, 1000)])],
    )
    plan = vrp.models.to_plan(model_input)
    plan.vehicles[0].visit_indices = [0]
    # Arrival 2100 + 60 s against 1000: 1160 s, 20 minutes rounded up.
    assert vrp.constraint_costs(plan)["max_end_time_cost"]["costs"][0] == 20


def test_windows_choose_the_cheaper_order():
    # B's first window is over before anyone gets there and its second opens late; C closes
    # at 1000. Driving by B first would make C late, so the route serves B last.
    model_input = line(
        [VehicleModel(id="V", capacity=10, start_depot="D")],
        [visit("A"), visit("B", time_windows=[(0, 10), (2000, 4000)]), visit("C", max_end_time=1000)],
    )
    solution = solve(model_input)
    assert solution.feasible
    assert [stop.visit_id for stop in solution.routes["V"]][-1] == "B"


@pytest.mark.parametrize(
    ("fields", "message"),
    [
        ({"time_windows": [(10, 5)]}, "ends before it starts"),
        ({"time_windows": [(0, 500), (400, 900)]}, "starts before the one before it ends"),
        ({"time_windows": [(0, 500)], "min_start_time": 10}, "not both"),
        ({"time_windows": [(0, 500)], "max_end_time": 600}, "not both"),
    ],
)
def test_malformed_windows_are_refused(fields, message):
    with pytest.raises(ValueError, match=message):
        visit("A", **fields)


def test_compiled_windows_set_min_and_max():
    built = vrp.Visit("A", "A", 1, 1, 0, 0, 60, time_windows=[(100, 200), (300, 400)])
    assert (built.min_start_time, built.max_end_time) == (100, 400)
    assert built.time_windows == [(100, 200), (300, 400)]


# --- Breaks ----------------------------------------------------------------------


def test_a_break_moves_the_later_arrivals_and_is_reported():
    # A at 100, B at 260 without a break. A break of [200, 300] cannot wait for B, so it is
    # taken after A: the driver waits until 200, rests until 250 and reaches B at 350.
    model_input = line(
        [
            VehicleModel(
                id="V",
                capacity=10,
                start_depot="D",
                breaks=[BreakModel(earliest_start=200, latest_start=300, duration=50)],
                initial_route=["A", "B"],
            )
        ],
        [visit("A"), visit("B")],
    )
    solution = solve(model_input, seconds=0)
    assert [stop.arrival_time for stop in solution.routes["V"]] == [100, 350]
    assert [(b.break_index, b.start_time, b.duration, b.position) for b in solution.breaks["V"]] == [(0, 200, 50, 1)]
    metrics = solution.vehicle_metrics["V"]
    assert metrics.break_seconds == 50 and metrics.end_time == 410
    assert solution.feasible


def test_a_break_after_the_last_visit_moves_the_end():
    model_input = line(
        [
            VehicleModel(
                id="V",
                capacity=10,
                start_depot="D",
                end_depot="D",
                breaks=[BreakModel(earliest_start=150, latest_start=1000, duration=30)],
                initial_route=["A"],
            )
        ],
        [visit("A")],
    )
    solution = solve(model_input, seconds=0)
    # A at 100, departs 160; the break waits until then, then the drive home.
    assert [(b.start_time, b.position) for b in solution.breaks["V"]] == [(160, 1)]
    assert solution.vehicle_metrics["V"].end_time == 160 + 30 + 100


def test_a_late_break_is_hard_and_a_route_ending_early_takes_none():
    late = BreakModel(earliest_start=0, latest_start=60, duration=30)
    vehicle = VehicleModel(id="V", capacity=10, start_depot="D", departure_time=600, breaks=[late])
    plan = vrp.models.to_plan(line([vehicle], [visit("A")]))
    plan.vehicles[0].visit_indices = [0]
    assert vrp.constraint_costs(plan)["vehicle_break_cost"]["costs"][0] == 9  # 540 s late
    assert vrp.calculate_score(plan).hard == -9
    assert plan.vehicles[0].break_start_times == [600]
    evening = BreakModel(earliest_start=20 * HOUR, latest_start=21 * HOUR, duration=30)
    plan = vrp.models.to_plan(
        line([VehicleModel(id="V", capacity=10, start_depot="D", breaks=[evening])], [visit("A")])
    )
    plan.vehicles[0].visit_indices = [0]
    vrp.calculate_score(plan)
    assert plan.vehicles[0].break_start_times == [-1] and plan.vehicles[0].break_positions == [-1]


def test_breaks_are_solved_into_their_windows():
    # Eight visits on a long line and a lunch break: the solve keeps every break in its window.
    ids = [f"S{k}" for k in range(8)]
    durations = {a: {b: 600 * abs(i - j) for j, b in enumerate(["D", *ids])} for i, a in enumerate(["D", *ids])}
    model_input = RoutingInput(
        depots=[DepotModel(id="D", location=(0.0, 0.0))],
        vehicles=[
            VehicleModel(
                id=v,
                capacity=10,
                start_depot="D",
                end_depot="D",
                departure_time=8 * HOUR,
                breaks=[BreakModel(earliest_start=9 * HOUR, latest_start=10 * HOUR, duration=1800)],
            )
            for v in ("V1", "V2")
        ],
        visits=[VisitModel(id=k, location=(0.0, 0.01 * i), service_duration=900) for i, k in enumerate(ids)],
        profiles={"default": {"durations": durations}},
    )
    solution = solve(model_input)
    assert solution.feasible and not solution.unassigned
    for taken in solution.breaks.values():
        for pause in taken:
            assert 9 * HOUR <= pause.start_time <= 10 * HOUR


@pytest.mark.parametrize(
    ("breaks", "message"),
    [
        ([{"earliest_start": 100, "latest_start": 50, "duration": 10}], "before earliest_start"),
        ([{"earliest_start": 0, "latest_start": 50, "duration": -1}], "greater than or equal to 0"),
        (
            [
                {"earliest_start": 500, "latest_start": 600, "duration": 10},
                {"earliest_start": 100, "latest_start": 600, "duration": 10},
            ],
            "in the order they are taken",
        ),
    ],
)
def test_malformed_breaks_are_refused(breaks, message):
    with pytest.raises(ValueError, match=message):
        VehicleModel(id="V", capacity=1, start_depot="D", breaks=breaks)


def test_the_compiled_checks_refuse_what_the_models_refuse():
    locations = [vrp.Location(0.0, 0.0), vrp.Location(0.0, 0.001)]
    visits = [vrp.Visit("A", "A", 1, 1, 0, 1000, 60)]
    with pytest.raises(ValueError, match="in the order they are taken"):
        vrp.VehicleRoutePlan(
            "p", locations, [vrp.Vehicle("V", 1, 0, breaks=[vrp.Break(500, 600, 1), vrp.Break(0, 600, 1)])], visits
        )
    with pytest.raises(ValueError, match="same dimensions"):
        vrp.VehicleRoutePlan("p", locations, [vrp.Vehicle("V", 1, 0, capacities=[1]), vrp.Vehicle("W", 1, 0)], visits)


def test_the_three_together_solve_feasibly_with_full_assert():
    model_input = line(
        [
            VehicleModel(
                id=v,
                capacity=10,
                capacities=[100],
                start_depot="D",
                end_depot="D",
                breaks=[BreakModel(earliest_start=300, latest_start=900, duration=120)],
            )
            for v in ("V1", "V2")
        ],
        [
            visit("A", demands=[60], time_windows=[(0, 200), (600, 2000)]),
            visit("B", demands=[60]),
            visit("C", demands=[30]),
            visit("E", demands=[10], time_windows=[(0, 400), (1000, 3000)]),
        ],
    )
    request = RoutePlanRequest(model_input=model_input, time_limit_seconds=0.5, random_seed=3, full_assert=True)
    solution = solve_request(request)
    assert solution.feasible and not solution.unassigned
    plan = vrp.models.to_plan(model_input)
    for vehicle in plan.vehicles:
        vehicle.visit_indices = [IDS.index(stop.visit_id) - 1 for stop in solution.routes[vehicle.id]]
    assert str(vrp.calculate_score(plan)) == solution.score


def test_the_new_costs_evaluate_only_the_vehicles_that_list_them():
    # The literal offset charges the vehicles in scope: the one with a break, not the other.
    from optimaru.vehicle_routing.constraints import VehicleBreakCost, get_constraints, score

    pause = BreakModel(earliest_start=10 * HOUR, latest_start=11 * HOUR, duration=60)
    model_input = line(
        [
            VehicleModel(id="V", capacity=10, start_depot="D", breaks=[pause]),
            VehicleModel(id="W", capacity=10, start_depot="D"),
        ],
        [visit("A")],
    )
    raw = vrp.constraint_costs(vrp.models.to_plan(model_input))
    assert raw["vehicle_break_cost"]["units"] == [0]
    assert raw["vehicle_capacities_cost"]["units"] == []
    picks = [*get_constraints(), VehicleBreakCost(level="soft", offset=5, clip=False)]
    assert score(raw, picks)[1] - score(raw, get_constraints())[1] == 5.0


def test_a_break_taken_while_waiting_is_not_waiting_and_unscored_plans_report_none():
    # A reached at 100, window opens at 500; a 100 s break from 200 fits in the wait.
    model_input = line(
        [
            VehicleModel(
                id="V",
                capacity=10,
                start_depot="D",
                breaks=[BreakModel(earliest_start=200, latest_start=300, duration=100)],
                initial_route=["A"],
            )
        ],
        [visit("A", min_start_time=500)],
    )
    solution = solve(model_input, seconds=0)
    assert [(b.start_time, b.position) for b in solution.breaks["V"]] == [(200, 0)]
    metrics = solution.vehicle_metrics["V"]
    assert (metrics.waiting_seconds, metrics.break_seconds, metrics.end_time) == (300, 100, 560)
    plan = vrp.models.to_plan(model_input)  # neither solved nor scored: no derived break fields
    assert vrp.models.route_breaks(plan) == {}
