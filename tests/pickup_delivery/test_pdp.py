"""Tests for the optimaru.pickup_delivery bindings.

The constraint semantics are covered exhaustively in the C++ suite
(`cpp/pdp_test.cpp`); these check that the Python surface exposes them
faithfully and that solving through the bindings produces a coherent plan.
"""

from __future__ import annotations

import pytest

import optimaru.pickup_delivery as pdp
from optimaru.pickup_delivery import models
from optimaru.pickup_delivery.constraints import TravelDistanceCost, get_constraints

from .._settings import set_setting


def test_request_solver_parameters_are_applied():
    config = pdp.SolverConfig()
    models.apply_solver_parameters(
        config,
        {
            "stop": {"target_score": None},
            "perturbation": {"enabled": False},
            "acceptance": {"late_acceptance_size": 7, "rule": "HILL_CLIMBING"},
        },
    )
    assert config.acceptance.late_acceptance_size == 7
    assert config.perturbation.enabled is False
    assert config.acceptance.rule == pdp.AcceptorType.HILL_CLIMBING
    with pytest.raises(ValueError, match="controlled by the solve request"):
        models.apply_solver_parameters(config, {"run": {"random_seed": 3}})


def hour_minute(hour: int, minute: int) -> int:
    return hour * 3600 + minute * 60


def build_two_request_plan(demand: int = 4, capacity: int = 10) -> pdp.PdpRoutePlan:
    """One vehicle, two requests, laid out so every expectation is exact."""
    locations = [
        pdp.Location(43.77, 11.25),  # 0 depot
        pdp.Location(43.78, 11.26),  # 1 pickup 1
        pdp.Location(43.79, 11.27),  # 2 dropoff 1
        pdp.Location(43.76, 11.24),  # 3 pickup 2
        pdp.Location(43.75, 11.23),  # 4 dropoff 2
    ]
    open_, close = hour_minute(8, 0), hour_minute(18, 0)
    nodes = [
        pdp.Node("p1", 1, open_, close, 300, 0, True),
        pdp.Node("d1", 2, open_, close, 300, 0, False),
        pdp.Node("p2", 3, open_, close, 300, 1, True),
        pdp.Node("d2", 4, open_, close, 300, 1, False),
    ]
    deliveries = [
        pdp.Delivery("r1", 0, 1, demand),
        pdp.Delivery("r2", 2, 3, demand),
    ]
    vehicles = [pdp.Vehicle("1", capacity, 0, hour_minute(7, 0))]
    return pdp.PdpRoutePlan("tiny", locations, vehicles, nodes, deliveries)


def test_ordered_pair_is_feasible():
    plan = build_two_request_plan()
    plan.vehicles[0].node_indices = [0, 1, 2, 3]
    plan.rebuild_unassigned_pool()
    score = pdp.calculate_score(plan)
    assert score.hard == 0
    assert score.medium == 0
    assert score.soft < 0
    assert score.is_feasible()


def test_dropoff_before_pickup_is_infeasible():
    plan = build_two_request_plan()
    plan.vehicles[0].node_indices = [1, 0, 2, 3]  # d1 before p1
    plan.rebuild_unassigned_pool()
    assert pdp.calculate_score(plan).hard < 0


def test_half_routed_request_is_infeasible():
    plan = build_two_request_plan()
    plan.vehicles[0].node_indices = [0, 2, 3]  # p1 routed, d1 dropped
    plan.rebuild_unassigned_pool()
    assert pdp.calculate_score(plan).hard < 0


def test_fully_dropped_request_is_medium_not_hard():
    plan = build_two_request_plan()
    plan.vehicles[0].node_indices = [2, 3]  # request 1 dropped entirely
    plan.rebuild_unassigned_pool()
    score = pdp.calculate_score(plan)
    assert score.hard == 0
    assert score.medium == -10  # 5 + 5 service minutes
    assert "r1" in plan.unassigned_delivery_ids()


def test_capacity_is_a_running_peak_not_a_route_total():
    """Two overlapping requests break capacity; the same two in sequence do not."""
    overlapping = build_two_request_plan(demand=6)
    overlapping.vehicles[0].node_indices = [0, 2, 1, 3]  # p1 p2 d1 d2
    overlapping.rebuild_unassigned_pool()
    assert pdp.calculate_score(overlapping).hard == -2  # 12 carried vs capacity 10

    sequential = build_two_request_plan(demand=6)
    sequential.vehicles[0].node_indices = [0, 1, 2, 3]  # p1 d1 p2 d2
    sequential.rebuild_unassigned_pool()
    assert pdp.calculate_score(sequential).hard == 0


def test_solve_produces_a_feasible_coherent_plan():
    plan = pdp.build_random_instance(request_count=20, vehicle_count=3, seed=7)

    config = pdp.SolverConfig()
    config.stop.time_limit_seconds = 3.0
    config.run.random_seed = 7
    pdp.Solver(config).solve(plan)

    assert plan.score.is_feasible()

    # Every stop is routed exactly once, or sits in the unassigned pool.
    seen: list[int] = []
    for vehicle in plan.vehicles:
        seen.extend(vehicle.node_indices)
    seen.extend(plan.unassigned_node_indices)
    assert sorted(seen) == list(range(len(plan.nodes)))

    # The reported score survives a from-scratch recompute.
    reported = (plan.score.hard, plan.score.medium, plan.score.soft)
    recomputed = pdp.calculate_score(plan)
    assert (recomputed.hard, recomputed.medium, recomputed.soft) == reported


def test_alns_knobs_are_settable():
    config = pdp.SolverConfig()
    config.acceptance.rule = pdp.AcceptorType.RECORD_TO_RECORD_TRAVEL
    config.ruin_recreate.selection_type = pdp.OperatorSelectionType.ALPHA_UCB
    config.ruin_recreate.regret_k = 4
    config.ruin_recreate.blink_rate = 0.02
    config.ruin_recreate.sisr_ruin = False
    config.custom_moves.pair = False
    assert config.ruin_recreate.regret_k == 4
    assert config.acceptance.rule == pdp.AcceptorType.RECORD_TO_RECORD_TRAVEL

    with pytest.raises(TypeError):
        config.ruin_recreate.regret_k = "three"


def test_request_move_knobs_are_settable():
    config = pdp.SolverConfig()
    assert config.ruin_recreate.request_ruin is True
    assert config.custom_moves.bundle is True
    assert config.ruin_recreate.request_ruin_max_requests == 20
    assert config.custom_moves.bundle_max_requests == 3
    config.ruin_recreate.request_ruin = False
    config.custom_moves.bundle = False
    config.ruin_recreate.request_ruin_max_requests = 5
    config.custom_moves.bundle_max_requests = 2
    assert (config.ruin_recreate.request_ruin, config.custom_moves.bundle) == (False, False)
    assert (config.ruin_recreate.request_ruin_max_requests, config.custom_moves.bundle_max_requests) == (5, 2)


@pytest.mark.parametrize(
    "switches",
    [
        {"custom_moves": {"bundle": False}, "ruin_recreate": {"request_ruin": True}},
        {"custom_moves": {"bundle": True}, "ruin_recreate": {"request_ruin": False}},
    ],
)
def test_request_moves_alone_keep_every_request_whole(switches):
    """Only the operators under test: no stop-granular kick, no older pair move."""
    plan = pdp.build_random_instance(request_count=20, vehicle_count=3, seed=7)
    config = pdp.SolverConfig()
    config.stop.step_limit = 3000
    config.run.random_seed = 7
    config.run.full_assert = True
    config.perturbation.enabled = False
    config.custom_moves.pair = False
    config.custom_moves.pair_exchange = False
    config.ruin_recreate.pair_ruin = False
    for group, settings in switches.items():
        setattr(config, group, settings)
    pdp.Solver(config).solve(plan)

    assert plan.score.is_feasible()
    position = {}
    for vehicle_index, vehicle in enumerate(plan.vehicles):
        for at, node_index in enumerate(vehicle.node_indices):
            position[node_index] = (vehicle_index, at)
    assert sorted([*position, *plan.unassigned_node_indices]) == list(range(len(plan.nodes)))
    for delivery in plan.deliveries:
        pickup = position.get(delivery.pickup_node_index)
        dropoff = position.get(delivery.dropoff_node_index)
        assert (pickup is None) == (dropoff is None)
        if pickup is not None:
            assert pickup[0] == dropoff[0] and pickup[1] < dropoff[1]


def test_soft_time_windows_are_broken_by_the_stop_moves_not_the_request_moves():
    """The request moves only place a request inside its windows, whatever level they are scored on.

    Here no stop can be reached in time. With the windows soft, routing a request late
    beats leaving it out, and the plan that does so comes from the engine's own moves.
    """
    from optimaru.pickup_delivery.constraints import MaxEndTimeCost, get_constraints

    plan = build_two_request_plan()
    nodes = []
    for node in plan.nodes:
        node.max_end_time = hour_minute(7, 0)  # the vehicle leaves at 7:00
        nodes.append(node)
    plan = pdp.PdpRoutePlan("late", plan.locations, plan.vehicles, nodes, plan.deliveries)

    picks = [pick for pick in get_constraints() if pick.name != "max_end_time_cost"]
    picks.append(MaxEndTimeCost(level="soft"))
    config = pdp.SolverConfig()
    config.stop.step_limit = 20_000
    config.run.random_seed = 3
    pdp.Solver(config).solve_with_constraints(plan, picks)

    assert plan.unassigned_node_indices == []
    assert (plan.score.hard, plan.score.medium) == (0, 0)
    # The default constraints call the same plan late.
    assert pdp.calculate_score(plan).hard < 0


def _request(name="R", pickup="P", dropoff="D"):
    return models.DeliveryModel(
        id=name,
        demand=1,
        # Service minutes make dropping the request cost medium.
        pickup=models.StopModel(id=pickup, location=(0, 1), service_duration=60),
        dropoff=models.StopModel(id=dropoff, location=(0, 2), service_duration=60),
    )


def test_profiles_become_matrices_over_depots_then_stops():
    data = models.PdpInput(
        depots=[models.DepotModel(id="H", location=(0, 0))],
        vehicles=[models.VehicleModel(id="V", capacity=1, start_depot="H")],
        deliveries=[_request()],
        profiles={
            "default": models.TravelProfile(
                durations={"H": {"P": 3, "D": 5}, "P": {"H": 7, "D": 11}, "D": {"H": 13, "P": 17}},
                distances={"H": {"P": 30}},
                missing_value=500,
            )
        },
    )
    plan = models.to_plan(data)
    assert plan.profile_count == 1
    assert (plan.driving_time(0, 1), plan.driving_time(1, 2), plan.driving_time(2, 0)) == (3, 11, 13)
    assert (plan.driving_distance(0, 1), plan.driving_distance(1, 0), plan.driving_distance(1, 1)) == (30, 500, 0)

    with pytest.raises(ValueError, match="non-negative"):
        models.TravelProfile(durations={"P": {"D": -1}})
    with pytest.raises(ValueError, match="distances is empty"):
        models.TravelProfile(distances={})
    with pytest.raises(ValueError, match="profile_index 2 is not one of the 1 profiles"):
        pdp.PdpRoutePlan("bad", [pdp.Location(0, 0)], [pdp.Vehicle("V", 1, 0, profile_index=2)], [], [])
    with pytest.raises(ValueError, match="out of range"):
        pdp.PdpRoutePlan("bad", [pdp.Location(0, 0)], [pdp.Vehicle("V", 1, 0, end_location_index=1)], [], [])
    with pytest.raises(ValueError, match="unknown places"):
        models.PdpInput(
            depots=data.depots,
            vehicles=data.vehicles,
            deliveries=data.deliveries,
            profiles={"default": models.TravelProfile(durations={"H": {"X": 1}})},
        )
    with pytest.raises(ValueError, match="unknown end_depot"):
        models.PdpInput(
            depots=data.depots,
            vehicles=[models.VehicleModel(id="V", capacity=1, start_depot="H", end_depot="X")],
            deliveries=data.deliveries,
        )
    with pytest.raises(ValueError, match="share the ids"):
        models.PdpInput(depots=[models.DepotModel(id="P", location=(0, 0))], vehicles=[], deliveries=[_request()])


def test_json_vehicles_default_to_twenty_stops_and_open_routes():
    """JSON contract defaults: 20-stop limit, one-way. C++ vehicles have both off."""
    vehicle = models.VehicleModel(id="V", capacity=1, start_depot="H")
    assert vehicle.max_stops == 20
    assert vehicle.end_depot is None
    depots = [models.DepotModel(id="H", location=(0, 0))]
    core = models.to_plan(models.PdpInput(depots=depots, vehicles=[vehicle], deliveries=[])).vehicles[0]
    assert (core.max_stops, core.end_location_index, core.profile_index) == (20, -1, 0)
    assert pdp.Vehicle("V", 1, 0).max_stops == 0


def _solve(vehicle_fields, durations, *, depots=("H",), distances=None, constraints=None):
    request = models.PdpRequest(
        timelimit=0.2,
        model_input=models.PdpInput(
            depots=[models.DepotModel(id=name, location=(0, 0)) for name in depots],
            vehicles=[models.VehicleModel(id="V", capacity=1, start_depot="H", **vehicle_fields)],
            deliveries=[_request()],
            profiles={"default": models.TravelProfile(durations=durations, distances=distances)},
        ),
    )
    return models.solve_request(request, constraints=constraints)


# start -> P 10, P -> D 20, D -> start 100 (asymmetric on purpose).
LEGS = {"H": {"P": 10, "D": 30}, "P": {"H": 10, "D": 20}, "D": {"H": 100, "P": 20}}


def test_routes_are_open_unless_the_vehicle_has_an_end_depot():
    """One-way by default: the route ends at the dropoff and no closing leg is scored."""
    one_way = _solve({}, LEGS)
    assert one_way.feasible and not one_way.unassigned
    assert [stop.stop_id for stop in one_way.routes["V"]] == ["P", "D"]
    assert one_way.total_driving_seconds == 30
    assert one_way.score == "0hard/0medium/-30soft"
    # Post-processed per-vehicle figures: P arrives at 10 and leaves at 70,
    # D arrives at 90 and leaves at 150; the open route ends there.
    assert one_way.vehicle_metrics["V"].model_dump() == {
        "stops": 2,
        "requests": 1,
        "peak_load": 1,
        "delivered": 1,
        "driving_seconds": 30,
        "driving_meters": one_way.total_driving_meters,
        "departure_time": 0,
        "end_time": 150,
        "route_duration_seconds": 150,
        "waiting_seconds": 0,
        "service_seconds": 120,
    }

    round_trip = _solve({"end_depot": "H"}, LEGS)
    assert round_trip.feasible and not round_trip.unassigned
    assert [stop.stop_id for stop in round_trip.routes["V"]] == ["P", "D"]
    assert round_trip.total_driving_seconds == 130
    assert round_trip.score == "0hard/0medium/-130soft"
    closed = round_trip.vehicle_metrics["V"]
    assert (closed.driving_seconds, closed.end_time) == (130, 250)

    vehicle = pdp.Vehicle("V", 1, 0)
    assert (vehicle.end_location_index, vehicle.profile_index) == (-1, 0)
    vehicle.end_location_index = 0
    assert vehicle.end_location_index == 0


def test_a_route_may_end_at_another_depot():
    durations = LEGS | {"D": {"H": 100, "P": 20, "E": 4}}
    solution = _solve({"end_depot": "E"}, durations, depots=("H", "E"))
    assert solution.total_driving_seconds == 10 + 20 + 4
    assert solution.vehicle_metrics["V"].end_time == 10 + 60 + 20 + 60 + 4


def test_a_request_reachable_only_over_a_missing_pair_stays_unassigned():
    # P -> D is not given: it costs the missing value, which no time window of the day
    # survives, so the request waits rather than arrive days late.
    solution = _solve({}, {"H": {"P": 10}})
    assert solution.feasible and solution.unassigned == ["R"]


def test_travel_distance_cost_reads_the_distance_matrix():
    picks = [*get_constraints(), TravelDistanceCost(weight=1)]
    solution = _solve({}, LEGS, distances={"H": {"P": 5}, "P": {"D": 6}}, constraints=picks)
    assert solution.total_driving_meters == 11
    assert solution.score == "0hard/0medium/-41soft"  # 30 seconds, 11 meters


def test_each_vehicle_drives_on_its_profile():
    places = ["H", "P", "D", "Q", "E"]
    request = models.PdpRequest(
        timelimit=0.2,
        model_input=models.PdpInput(
            depots=[models.DepotModel(id="H", location=(0, 0))],
            vehicles=[
                models.VehicleModel(id="bike", capacity=5, start_depot="H", profile="bike"),
                models.VehicleModel(id="car", capacity=5, start_depot="H", profile="car"),
            ],
            deliveries=[_request(), _request("S", "Q", "E")],
            profiles={
                "car": models.TravelProfile(durations={a: {b: 10 for b in places} for a in places}),
                "bike": models.TravelProfile(durations={a: {b: 40 for b in places} for a in places}),
            },
        ),
    )
    for constraints in (None, get_constraints()):
        solution = models.solve_request(request, constraints=constraints)
        assert solution.routes["bike"] == []
        assert len(solution.routes["car"]) == 4
        assert solution.total_driving_seconds == 40


def _steps(steps):
    config = pdp.SolverConfig()
    config.stop.step_limit = steps
    return config


def test_package_solve_solves_in_place_and_returns_the_plan():
    plan = pdp.build_random_instance(request_count=8, vehicle_count=3, seed=7)
    config = _steps(1500)
    assert pdp.solve(plan, config=config, random_seed=7, full_assert=True) is plan
    assert any(vehicle.node_indices for vehicle in plan.vehicles)
    assert str(plan.score) == str(pdp.calculate_score(plan))
    assert config.run.full_assert is False  # the keyword overrides go to a copy


def test_package_solve_with_constraints_equals_solve_with_constraints():
    from optimaru.pickup_delivery.constraints import get_constraints

    by_package = pdp.build_random_instance(request_count=8, vehicle_count=3, seed=7)
    by_solver = pdp.build_random_instance(request_count=8, vehicle_count=3, seed=7)
    pdp.solve(by_package, config=_steps(1500), random_seed=7, constraints=get_constraints())
    config = _steps(1500)
    config.run.random_seed = 7
    pdp.Solver(config).solve_with_constraints(by_solver, get_constraints())
    assert str(by_package.score) == str(by_solver.score)


@pytest.mark.parametrize(
    ("field", "value", "message"),
    [
        ("run.parallel_solver_count", 0, "must be positive"),
        ("acceptance.late_acceptance_size", -1, "must be >= 0"),
        ("ruin_recreate.rewards", [1.0, 2.0], "exactly 4 values"),
        ("ruin_recreate.request_ruin_max_requests", 0, "must be positive"),
        ("custom_moves.bundle_max_requests", 0, "must be positive"),
    ],
)
def test_config_rejects_out_of_range_values(field, value, message):
    with pytest.raises(ValueError, match=message):
        set_setting(pdp.SolverConfig(), field, value)


def test_package_solve_forwards_the_stop_and_the_callback(monkeypatch):
    seen = {}

    class Recorder:
        def __init__(self, config):
            seen["limit"] = config.stop.target_score
            seen["callback"] = config.run.on_new_best

        def solve(self, problem):
            seen["solved"] = problem

    monkeypatch.setattr(pdp, "Solver", Recorder)
    callback = lambda step, score: None  # noqa: E731
    problem = pdp.build_random_instance(request_count=8, vehicle_count=3, seed=7)
    pdp.solve(problem, stop_at_first_feasible=True, on_new_best=callback)
    assert seen["limit"] == (0, -(2**63), -(2**63))
    assert seen["callback"] is not None and seen["solved"] is problem


def test_package_solve_reports_new_bests():
    calls = []
    pdp.solve(
        pdp.build_random_instance(request_count=8, vehicle_count=3, seed=7),
        config=_steps(300),
        on_new_best=lambda step, score: calls.append(step),
    )
    assert calls


def _new_bests(acceptor) -> list:
    # A step limit only: the 4,000 steps end long before the default 30 s, so the cooling
    # follows the step count and a seed repeats.
    config = pdp.SolverConfig()
    config.stop.step_limit = 4000
    config.run.random_seed = 5
    config.acceptance.rule = acceptor
    calls = []
    plan = pdp.build_random_instance(request_count=30, vehicle_count=5, seed=3)
    pdp.solve(plan, config=config, on_new_best=lambda step, score: calls.append(step))
    return calls


def test_simulated_annealing_is_not_hill_climbing():
    """Simulated annealing starts at the automatic temperature (1% of the start's soft level):
    at the engine's own (0, 0) it took no worsening move, which is hill climbing."""
    assert _new_bests(pdp.AcceptorType.SIMULATED_ANNEALING) != _new_bests(pdp.AcceptorType.HILL_CLIMBING)
