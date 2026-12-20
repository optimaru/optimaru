"""optimaru.vehicle_routing.constraints — an API for picking the cost function declaratively.

"Which constraints are on", the catalog (`constraint_info()`), the five knobs, repeated
picks and the medium level are covered here. Per-constraint values are covered by
`test_routing.py` and the C++ tests (one hand-calculated positive and zero case each).
"""

import random
from types import SimpleNamespace

import pytest

import optimaru.vehicle_routing as vrp
from optimaru._constraint import instance_keys
from optimaru.vehicle_routing import constraints as specs
from optimaru.vehicle_routing.constraints import (
    EnclosingCircleRadiusCost,
    LatencyCost,
    Level,
    MaxEndTimeCost,
    MaxStopsCost,
    MinCapacityUtilizationCost,
    RouteDurationCost,
    TravelTimeCost,
    UnassignedVisitsCost,
    VehicleCapacityCost,
    get_constraints,
    score,
    travel_time_cost,
    unassigned_visits_cost,
    vehicle_capacity_cost,
)
from optimaru.vehicle_routing.models import DepotModel, RoutingInput, TravelProfile, VehicleModel, VisitModel, to_plan

MEDIUM_UNIT = 1_000_000_000  # the domain's medium fold (into soft)


def small_plan():
    """2 vehicles / 6 visits around Seoul; capacities force a split."""
    locations = [
        vrp.Location(37.5665, 126.9780),  # 0: V1 depot
        vrp.Location(37.4979, 127.0276),  # 1: V2 depot
    ]
    visit_coords = [
        (37.5700, 126.9820),
        (37.5610, 126.9905),
        (37.5512, 126.9882),
        (37.5040, 127.0250),
        (37.5133, 127.1001),
        (37.4901, 127.0330),
    ]
    visits = []
    for i, (lat, lon) in enumerate(visit_coords):
        locations.append(vrp.Location(lat, lon))
        visits.append(vrp.Visit(f"C{i}", f"Customer {i}", 2 + i, 2, 8 * 3600, 20 * 3600, 600))
    vehicles = [
        vrp.Vehicle("V1", 6, 0, departure_time=7 * 3600),
        vrp.Vehicle("V2", 6, 1, departure_time=7 * 3600),
    ]
    return vrp.VehicleRoutePlan("test", locations, vehicles, visits)


def solve(constraints=None, seconds=0.4, seed=7):
    plan = small_plan()
    cfg = vrp.SolverConfig()
    cfg.stop.time_limit_seconds = seconds
    cfg.run.random_seed = seed
    vrp.Solver(cfg).solve_with_constraints(plan, constraints)
    return plan


def test_solve_without_constraints_scores_the_vehicle_limits():
    """`Solver.solve(plan)` scores on the default constraints: a vehicle's `fixed_cost` and
    `max_stops` are charged without asking for them (they were left out before)."""
    cfg = vrp.SolverConfig()
    cfg.stop.step_limit = 2000
    plan = small_plan()
    for vehicle in plan.vehicles:
        vehicle.fixed_cost = 5000.0
        vehicle.max_stops = 2
    vrp.Solver(cfg).solve(plan)
    costs = vrp.constraint_costs(plan)
    assert sum(costs["vehicle_fixed_cost"]["costs"]) > 0
    assert str(plan.score) == str(vrp.calculate_score(plan))
    # Two stops a vehicle at most: the rest wait in the pool, priced on medium.
    assert all(len(v.visit_indices) <= 2 for v in plan.vehicles)
    assert sum(costs["max_stops_cost"]["costs"]) == 0


def test_list_constraints_matches_the_spec_names():
    """Names carried by specs must be names the core actually knows."""
    # Unit constraints first, the two global constraints (visit_group_cost, unassigned_visits_cost) after.
    available = vrp.list_constraints()
    assert available == [
        "vehicle_capacity_cost",
        "vehicle_capacities_cost",
        "max_end_time_cost",
        "vehicle_break_cost",
        "travel_time_cost",
        "travel_distance_cost",
        "max_travel_time_cost",
        "max_route_duration_cost",
        "vehicle_max_end_time_cost",
        "max_stops_cost",
        "max_route_radius_cost",
        "enclosing_circle_radius_cost",
        "min_capacity_utilization_cost",
        "route_duration_cost",
        "latency_cost",
        "vehicle_fixed_cost",
        "visit_order_cost",
        "backhaul_order_cost",
        "profile_forbidden_visit_cost",
        "profile_preferred_visit_cost",
        "visit_group_cost",
        "unassigned_visits_cost",
    ]
    for spec in get_constraints():
        assert spec.name in available


def test_route_policy_costs_are_exposed():
    plan = small_plan()
    vehicle = plan.vehicles[0]
    vehicle.visit_indices = [0, 1, 2]
    vehicle.max_stops = 2
    vehicle.max_travel_time = 1
    vehicle.max_route_duration = 1
    vehicle.max_end_time = vehicle.departure_time + 1
    vehicle.fixed_cost = 25
    vehicle.max_route_radius_meters = 1
    plan.rebuild_unassigned_pool()
    costs = vrp.constraint_costs(plan)
    assert costs["max_stops_cost"]["costs"][0] == 1
    assert costs["max_travel_time_cost"]["costs"][0] > 0
    assert costs["max_route_duration_cost"]["costs"][0] > 0
    assert costs["vehicle_max_end_time_cost"]["costs"][0] > 0
    assert costs["vehicle_fixed_cost"]["costs"][0] == 25
    assert costs["max_route_radius_cost"]["costs"][0] > 0


def test_default_constraints_reproduce_the_monolithic_cost_function():
    """A cost function assembled from all default specs must equal the monolithic scoring."""
    plan = solve(get_constraints())
    recomputed = vrp.calculate_score(plan)
    assert plan.score.hard == recomputed.hard
    assert plan.score.medium == recomputed.medium
    assert plan.score.soft == pytest.approx(recomputed.soft)


def _folded(levels):
    """A hard / medium / soft score as `score()` reports it: medium folded into soft."""
    return (levels.hard, levels.medium * MEDIUM_UNIT + levels.soft)


def _deadline_plan(waiting: bool, end_depot: bool):
    """small_plan with a tight deadline on V1 and one before V2's departure (late even idle)."""
    plan = small_plan()
    first, second = plan.vehicles
    if not waiting:  # every window open when the vehicles leave: no visit waits
        first.departure_time = second.departure_time = 8 * 3600
    first.max_end_time = first.departure_time + 1800
    second.max_end_time = second.departure_time - 60
    if end_depot:
        first.end_location_index = first.start_location_index
        second.end_location_index = first.start_location_index
    return plan


@pytest.mark.parametrize("waiting", [False, True])
@pytest.mark.parametrize("end_depot", [False, True])
def test_a_vehicle_deadline_is_scored_on_the_core_path_as_the_assembly_scores_it(waiting, end_depot):
    """`Vehicle.max_end_time` is priced by `calculate_score` and `Solver.solve` too, bit for bit
    as the default constraints price it: random layouts, an idle vehicle included, then a solve
    under full_assert."""
    rng = random.Random(5)
    plan = _deadline_plan(waiting, end_depot)
    deadlines = [vehicle.max_end_time for vehicle in plan.vehicles]
    for _ in range(40):
        routes = [[], []]
        for visit in range(len(plan.visits)):
            pick = rng.randrange(3)
            if pick < 2:
                routes[pick].append(visit)
        for vehicle, route in zip(plan.vehicles, routes):
            vehicle.visit_indices = route
        plan.rebuild_unassigned_pool()
        core = vrp.calculate_score(plan)
        assert _folded(core) == tuple(score(vrp.constraint_costs(plan)))
        for vehicle in plan.vehicles:
            vehicle.max_end_time = 0
        assert vrp.calculate_score(plan).hard > core.hard  # the deadlines are charged
        for vehicle, deadline in zip(plan.vehicles, deadlines):
            vehicle.max_end_time = deadline

    cfg = vrp.SolverConfig()
    cfg.stop.step_limit = 3000
    cfg.run.random_seed = 3
    cfg.run.full_assert = True
    vrp.Solver(cfg).solve(plan)
    assert plan.score.hard < 0  # V2 is late even idle
    assert _folded(plan.score) == tuple(score(vrp.constraint_costs(plan)))


def test_solve_request_without_constraints_scores_on_the_default_constraints(monkeypatch):
    """A request without constraints is solved by `Solver.solve`, whatever limits its vehicles set,
    and its score is the default constraints' score of the routes it returns."""
    from optimaru.vehicle_routing import models

    calls = []

    class Recording:
        def __init__(self, cfg):
            self.solver = vrp.Solver(cfg)

        def solve(self, plan):
            calls.append("solve")
            self.solver.solve(plan)

        def solve_with_constraints(self, plan, constraints):
            calls.append("solve_with_constraints")
            self.solver.solve_with_constraints(plan, constraints)

    monkeypatch.setattr(models._core, "Solver", Recording)

    def request(**limits):
        return models.RoutePlanRequest(
            model_input=models.RoutingInput(
                depots=[models.DepotModel(id="D", location=(37.5665, 126.9780))],
                vehicles=[
                    models.VehicleModel(id=f"V{i}", capacity=6, start_depot="D", departure_time=7 * 3600, **limits)
                    for i in range(2)
                ],
                visits=[
                    models.VisitModel(
                        id=f"C{i}",
                        location=(37.55 + 0.01 * i, 126.98 + 0.01 * i),
                        demand=2,
                        min_start_time=8 * 3600,
                        max_end_time=20 * 3600,
                        service_duration=600,
                    )
                    for i in range(6)
                ],
            ),
            time_limit_seconds=0.2,
            random_seed=1,
        )

    tight = request(max_end_time=7 * 3600 + 3600)
    solution = models.solve_request(tight)
    assert calls == ["solve"]
    plan = models.to_plan(models.with_initial_solution(tight, solution).model_input)
    plan.rebuild_unassigned_pool()
    assert solution.score == str(vrp.calculate_score(plan))
    assert _folded(vrp.calculate_score(plan)) == tuple(score(vrp.constraint_costs(plan)))
    # No route can end by 8:00, when the windows open: the deadline keeps the visits out.
    assert solution.unassigned
    calls.clear()
    limited = request(max_end_time=20 * 3600, max_stops=2)
    solution = models.solve_request(limited)
    assert calls == ["solve"]
    plan = models.to_plan(models.with_initial_solution(limited, solution).model_input)
    plan.rebuild_unassigned_pool()
    assert solution.score == str(vrp.calculate_score(plan))
    # Two stops a vehicle: max_stops is scored, so no route holds more.
    assert all(len(stops) <= 2 for stops in solution.routes.values())


def test_picking_a_subset_drops_the_other_terms():
    """Unlisted constraints are not scored — the travel-time term disappears entirely."""
    baseline = solve(get_constraints()).score
    assert baseline.soft < 0

    without_travel = solve([vehicle_capacity_cost, unassigned_visits_cost]).score
    assert without_travel.soft == 0


def test_reweighting_one_constraint_scales_only_that_term():
    """Raising only the travel-time weight grows soft only; hard stays put."""
    picks = [vehicle_capacity_cost, unassigned_visits_cost]
    base = solve([*picks, travel_time_cost]).score
    heavier = solve([*picks, TravelTimeCost(weight=10)]).score
    assert heavier.hard == base.hard
    assert heavier.soft < base.soft  # penalty, so more negative


def test_level_can_be_flipped():
    """Raising the level flips the solver's trade-off.

    With soft travel time, every visit gets served and the cost is paid in soft.
    Promoted to hard, driving itself becomes a hard cost while unassigned stays
    medium — levels are lexicographic — so the solver parks the vehicles."""
    picks = [unassigned_visits_cost]

    soft_level = solve([*picks, travel_time_cost]).score
    assert soft_level.medium == 0  # serves every visit
    assert soft_level.soft < 0

    hard_level = solve([*picks, TravelTimeCost(level="hard")]).score
    assert hard_level.medium < 0  # gives up visits instead
    assert hard_level.soft == 0
    assert hard_level.hard == 0  # nothing drives, so no hard cost either


def test_a_soft_constraint_can_move_to_medium():
    """On medium, travel time outranks every soft term and folds at the medium unit."""
    picks = [unassigned_visits_cost]
    soft_level = solve([*picks, travel_time_cost]).score
    medium_level = solve([*picks, TravelTimeCost(level=Level.MEDIUM)]).score

    assert soft_level.soft < 0
    assert medium_level.soft == 0
    assert medium_level.medium < 0


def test_a_level_can_be_given_by_name():
    named = solve([unassigned_visits_cost, TravelTimeCost(level="medium")]).score
    member = solve([unassigned_visits_cost, TravelTimeCost(level=Level.MEDIUM)]).score

    assert named.medium == member.medium


def test_core_refuses_an_unknown_level_like_the_python_base():
    pick = SimpleNamespace(name="unassigned_visits_cost", weight=None, level="firm", exponent=1.0)
    with pytest.raises(ValueError, match="level must be 'hard', 'medium' or 'soft', not 'firm'"):
        solve([pick])


def test_score_agrees_with_the_engine_when_a_constraint_moves_to_medium():
    picks = [vehicle_capacity_cost, unassigned_visits_cost, TravelTimeCost(level="medium")]
    plan = solve(picks)
    assert score(vrp.constraint_costs(plan), picks).hard == plan.score.hard
    assert plan.score.medium < 0


def test_default_instance_carries_no_overrides():
    """Module-level instances must keep the defaults (weight=None, level=None, exponent=1)."""
    for spec in get_constraints():
        assert (spec.weight, spec.level, spec.exponent) == (None, None, 1.0)
        assert getattr(specs, spec.name) is spec  # the instance is named after the constraint
    # The opt-in objectives pass no explicit weight=0: the C++ default is 0.
    assert specs.enclosing_circle_radius_cost.weight is None


# --- Pure-Python scoring (constraint_costs -> score) ------------------------


def _raw():
    """Raw per-constraint costs of one solved solution."""
    plan = solve(get_constraints())
    return vrp.constraint_costs(plan), plan


def test_score_reproduces_the_engine_hard_level():
    """The hard level of the Python score at default specs must match the engine."""
    raw, solution = _raw()
    assert score(raw).hard == vrp.calculate_score(solution).hard


def test_score_is_additive_over_the_picked_constraints():
    """The total score is the sum of per-constraint scores — unlisted terms simply drop out."""
    raw, _ = _raw()
    picked = get_constraints()
    full = score(raw, picked)
    parts = [score(raw, [spec]) for spec in picked]
    assert full.hard == sum(part.hard for part in parts)
    assert full.soft == pytest.approx(sum(part.soft for part in parts))


def test_score_reweighting_is_linear_without_rescoring():
    """Changing only the weight scales that term linearly — no rescoring."""
    raw, _ = _raw()
    base = score(raw, [travel_time_cost])
    ten = score(raw, [TravelTimeCost(weight=10)])
    factor = 10 / raw[travel_time_cost.name]["weight"]
    if base.hard:
        assert ten.hard == pytest.approx(base.hard * factor, rel=1e-6)
    else:
        assert ten.soft == pytest.approx(base.soft * factor, rel=1e-9)


# --- The catalog: constraint_info() ------------------------------------------

# (name, default_level, default_weight, default_enabled), list_constraints() order.
EXPECTED_INFO = [
    ("vehicle_capacity_cost", "hard", 1.0, True),
    ("vehicle_capacities_cost", "hard", 1.0, True),
    ("max_end_time_cost", "hard", 1.0, True),
    ("vehicle_break_cost", "hard", 1.0, True),
    ("travel_time_cost", "soft", 1.0, True),
    ("travel_distance_cost", "soft", 0.0, False),
    ("max_travel_time_cost", "hard", 1.0, True),
    ("max_route_duration_cost", "hard", 1.0, True),
    ("vehicle_max_end_time_cost", "hard", 1.0, True),
    ("max_stops_cost", "hard", 1.0, True),
    ("max_route_radius_cost", "hard", 1.0, True),
    ("enclosing_circle_radius_cost", "soft", 0.0, False),
    ("min_capacity_utilization_cost", "soft", 1.0, True),
    ("route_duration_cost", "soft", 0.0, False),
    ("latency_cost", "soft", 0.0, False),
    ("vehicle_fixed_cost", "soft", 1.0, True),
    ("visit_order_cost", "hard", 1000.0, True),
    ("backhaul_order_cost", "hard", 1000.0, True),
    ("profile_forbidden_visit_cost", "hard", 1000.0, True),
    ("profile_preferred_visit_cost", "soft", 600.0, True),
    ("visit_group_cost", "hard", 1000.0, True),
    ("unassigned_visits_cost", "medium", 1.0, True),
]


def test_constraint_info_reports_the_cpp_defaults():
    """The defaults live in C++ only; constraint_info() reads them off the default assembly."""
    # Not disruption_cost, the catalog's last row: it is in no default set (it needs a reference plan).
    rows = [row for row in vrp.constraint_info() if row.name != "disruption_cost"]
    assert [row.name for row in rows] == vrp.list_constraints()
    assert [(row.name, row.default_level, row.default_weight, row.default_enabled) for row in rows] == EXPECTED_INFO
    # Every constraint is flippable and none is a reward.
    assert all(row.level_flippable and not row.reward for row in rows)


def test_constraint_info_matches_the_raw_cost_metadata():
    """constraint_costs() reports the same defaults and carries the domain's medium fold on every entry."""
    plan = small_plan()
    plan.rebuild_unassigned_pool()
    raw = vrp.constraint_costs(plan)
    assert list(raw) == vrp.list_constraints()
    # Not disruption_cost, the catalog's last row: it is in no default set (it needs a reference plan).
    for row in vrp.constraint_info():
        if row.name == "disruption_cost":
            continue
        entry = raw[row.name]
        assert (entry["weight"], entry["level"]) == (
            row.default_weight,
            row.default_level,
        )
        assert (entry["level_flippable"], entry["reward"], entry["global"]) == (
            True,
            False,
            row.name in ("visit_group_cost", "unassigned_visits_cost"),
        )
        assert (entry["name"], entry["label"]) == (row.name, "")
        assert entry["medium_fold"] == {"kind": "into_soft", "unit": float(MEDIUM_UNIT)}


# --- The knobs ------------------------------------------------------------------


def _engine(score_):
    """The engine-level (hard, soft) of a hard / medium / soft plan score (medium folded into soft)."""
    return score_.hard, score_.medium * MEDIUM_UNIT + score_.soft


def _half_served_plan():
    """V1 serves C0-C2 (demand 6 = capacity); C3-C5 (600 s of service each) are left out: 30 medium minutes."""
    plan = small_plan()
    plan.vehicles[0].visit_indices = [0, 1, 2]
    plan.rebuild_unassigned_pool()
    return plan


def test_weight_none_means_the_component_default():
    """weight=None scores exactly like the explicit C++ default weights."""
    explicit = [type(spec)(weight=weight) for spec, (_, _, weight, _) in zip(get_constraints(), EXPECTED_INFO)]
    plan = _half_served_plan()
    raw = vrp.constraint_costs(plan)
    assert score(raw) == score(raw, explicit)
    assert score(raw) == _engine(vrp.calculate_score(plan))


def test_the_medium_level_folds_into_soft():
    plan = _half_served_plan()
    raw = vrp.constraint_costs(plan)
    assert raw["unassigned_visits_cost"]["costs"] == [30.0]
    monolithic = vrp.calculate_score(plan)
    assert (monolithic.hard, monolithic.medium) == (0, -30)
    assert score(raw) == (0, monolithic.soft - 30 * MEDIUM_UNIT)
    others = [spec for spec in get_constraints() if spec.name != "unassigned_visits_cost"]
    assert score(raw, [*others, UnassignedVisitsCost(level="hard")]) == (
        -30,
        monolithic.soft,
    )
    assert score(raw, [*others, UnassignedVisitsCost(level="soft")]) == (
        0,
        monolithic.soft - 30,
    )
    assert score(raw, [*others, UnassignedVisitsCost(weight=3)]) == (
        0,
        monolithic.soft - 90 * MEDIUM_UNIT,
    )


def test_a_demoted_medium_constraint_is_soft_in_the_engine_too():
    """level="soft" moves unassigned_visits_cost to soft in the solver.

    With driving hard, parking every vehicle wins; the dropped visits then cost
    soft minutes, not medium ones."""
    picks = [
        vehicle_capacity_cost,
        UnassignedVisitsCost(level="soft"),
        TravelTimeCost(level="hard"),
    ]
    plan = solve(picks)
    assert (plan.score.hard, plan.score.medium) == (0, 0)
    assert plan.score.soft == -60  # all six visits dropped, 10 minutes each
    assert score(vrp.constraint_costs(plan), picks) == (
        plan.score.hard,
        plan.score.soft,
    )


def test_the_plugin_solve_reports_each_level_unfolded():
    """plan.score on the plugin path reads the calculator's three levels, not a decoded fold.

    A soft total of 10^9 or more stays on the soft level instead of spilling into medium."""
    weight = 10_000_000
    picks = [
        vehicle_capacity_cost,
        unassigned_visits_cost,
        TravelTimeCost(weight=weight),
    ]
    plan = solve(picks)
    raw = vrp.constraint_costs(plan)
    travel = sum(raw["travel_time_cost"]["costs"])
    unrouted = sum(raw["unassigned_visits_cost"]["costs"])
    assert travel * weight >= MEDIUM_UNIT  # the case a decoded fold would misfile
    assert (plan.score.hard, plan.score.medium, plan.score.soft) == (
        0,
        -unrouted,
        -weight * travel,
    )
    assert score(raw, picks) == _engine(plan.score)


def test_on_new_best_reports_the_levels_of_the_final_score():
    """on_new_best on the plugin path reports the same three levels as plan.score.

    The last new best is the returned solution, so with a soft total of 10^9 or
    more its report still equals plan.score instead of a decoded fold."""
    weight = 10_000_000
    picks = [
        vehicle_capacity_cost,
        unassigned_visits_cost,
        TravelTimeCost(weight=weight),
    ]
    reports = []
    plan = small_plan()
    cfg = vrp.SolverConfig()
    cfg.stop.time_limit_seconds = 0.4
    cfg.run.random_seed = 7
    cfg.run.on_new_best = lambda _step, best: reports.append((best.hard, best.medium, best.soft))
    vrp.Solver(cfg).solve_with_constraints(plan, picks)
    final = (plan.score.hard, plan.score.medium, plan.score.soft)
    assert final[2] <= -MEDIUM_UNIT
    assert reports and reports[-1] == final


@pytest.mark.parametrize("spec_class", [EnclosingCircleRadiusCost, RouteDurationCost, LatencyCost])
def test_the_weight_zero_objectives_are_opt_in(spec_class):
    """Weight 0 by default: listed and measured, but they move no score until weighted."""
    plan = small_plan()
    plan.vehicles[0].visit_indices = [0, 1, 2]
    plan.vehicles[1].visit_indices = [3, 4, 5]
    plan.rebuild_unassigned_pool()
    raw = vrp.constraint_costs(plan)
    name = spec_class.name
    assert sum(raw[name]["costs"]) > 0
    assert score(raw, [getattr(specs, name)]) == (0, 0.0)
    assert score(raw, [spec_class(weight=1)]).soft == pytest.approx(-sum(raw[name]["costs"]))


def test_on_new_best_with_two_workers_neither_hangs_nor_aborts():
    """Solver.solve releases the GIL, so two workers can call back (and raise) into Python."""
    cfg = vrp.SolverConfig()
    cfg.stop.time_limit_seconds = 0.3
    cfg.run.parallel_solver_count = 2
    calls = []
    cfg.run.on_new_best = lambda _step, best: calls.append(best)
    plan = small_plan()
    vrp.Solver(cfg).solve(plan)
    assert calls  # returned (a held GIL deadlocked here)

    def boom(_step, _best):
        raise RuntimeError("boom")

    cfg.run.on_new_best = boom
    with pytest.raises(RuntimeError, match="boom"):
        vrp.Solver(cfg).solve(small_plan())


def test_a_raising_on_new_best_stops_every_parallel_worker():
    """Four workers and a 30 s budget: the callback's exception (worker 0) stops the other
    workers too, so it reaches the caller at once instead of after their whole budget."""
    import time

    def boom(_step, _score):
        raise RuntimeError("boom")

    cfg = vrp.SolverConfig()
    cfg.stop.time_limit_seconds = 30.0
    cfg.run.parallel_solver_count = 4
    cfg.run.on_new_best = boom
    started = time.monotonic()
    with pytest.raises(RuntimeError, match="boom"):
        vrp.Solver(cfg).solve(small_plan())
    assert time.monotonic() - started < 10.0


def test_a_worker_thread_that_cannot_start_raises_instead_of_aborting():
    """Creating worker thread 1 fails (std::system_error, injected through the module's test
    seam): the worker already running is stopped and joined, and the error reaches the caller
    at once. A joinable std::thread destroyed on that path would call std::terminate."""
    import time

    from optimaru.vehicle_routing import _core

    cfg = vrp.SolverConfig()
    cfg.stop.time_limit_seconds = 30.0
    cfg.run.parallel_solver_count = 4
    _core._fail_worker_thread_start(1)
    try:
        started = time.monotonic()
        with pytest.raises(RuntimeError, match="injected worker thread creation failure"):
            vrp.Solver(cfg).solve(small_plan())
        assert time.monotonic() - started < 10.0
    finally:
        _core._fail_worker_thread_start(-1)


# --- repeated picks and the offset / clip knobs -----------------------------------

# Everything on a line, the position in seconds of driving from the depots.
HAND_PLACES = {"v": 0, "w": 0, "x": 0, "a": 100, "b": 300, "c": 600, "d": 900, "e": 1000}


def _hand_plan():
    """Vehicle v (capacity 1) on a, b; w on c; x idle; d and e in the pool (5 and 3 minutes).

    Raw per vehicle (v, w, x; the pool's cell is always 0): travel [300, 600, 0],
    capacity [1, 0, 0]; unassigned total 8 penalty minutes.
    """
    order = list(HAND_PLACES)
    routes = {"v": ["a", "b"], "w": ["c"], "x": []}
    model = RoutingInput(
        depots=[DepotModel(id=name, location=(37.5, 127.0)) for name in routes],
        vehicles=[
            VehicleModel(id=name, capacity=1 if name == "v" else 5, start_depot=name, initial_route=route)
            for name, route in routes.items()
        ],
        visits=[
            VisitModel(id=name, location=(37.5, 127.0), unassigned_penalty_minutes={"d": 5, "e": 3}.get(name, -1))
            for name in "abcde"
        ],
        profiles={
            "default": TravelProfile(
                durations={p: {q: abs(HAND_PLACES[p] - HAND_PLACES[q]) for q in order} for p in order}
            )
        },
    )
    plan = to_plan(model)
    plan.rebuild_unassigned_pool()
    return plan


def _zero_budget(picks):
    """The engine's score of the hand plan under `picks`: a solve with no time keeps it as it is."""
    plan = _hand_plan()
    cfg = vrp.SolverConfig()
    cfg.stop.time_limit_seconds = 0
    cfg.run.random_seed = 1
    vrp.Solver(cfg).solve_with_constraints(plan, picks)
    assert [list(vehicle.visit_indices) for vehicle in plan.vehicles] == [[0, 1], [2], []]
    assert list(plan.unassigned_visit_indices) == [3, 4]
    return _engine(plan.score)


REPEAT = [TravelTimeCost(), TravelTimeCost(weight=0.5, exponent=2)]


def test_a_repeated_pick_by_hand():
    """travel plus 0.5 x travel^2 per vehicle: 900 + 0.5 x (300^2 + 600^2) = 225900."""
    raw = vrp.constraint_costs(_hand_plan(), REPEAT)
    assert list(raw) == ["travel_time_cost", "travel_time_cost#2"]
    first, second = raw.values()
    assert first["costs"] == second["costs"] == [300.0, 600.0, 0.0, 0.0]
    assert (first["weight"], first["exponent"], second["weight"], second["exponent"]) == (1.0, 1.0, 0.5, 2.0)
    assert first["name"] == second["name"] == "travel_time_cost"
    assert second["default_weight"] == 1.0
    expected = (0, -(900 + 0.5 * (300**2 + 600**2)))
    assert expected == (0, -225900.0)
    assert score(raw, REPEAT) == expected
    # The default costs hold the name once; the second pick reads the same raw costs.
    assert score(vrp.constraint_costs(_hand_plan()), REPEAT) == expected
    assert _zero_budget(REPEAT) == expected


def test_identical_picks_count_twice():
    picks = [TravelTimeCost(), TravelTimeCost()]
    assert score(vrp.constraint_costs(_hand_plan()), picks) == (0, -1800.0)
    assert _zero_budget(picks) == (0, -1800.0)
    assert list(vrp.constraint_costs(_hand_plan(), picks)) == ["travel_time_cost", "travel_time_cost#2"]


def test_the_keys_follow_the_pick_order_of_each_name():
    picks = [
        TravelTimeCost(weight=1),
        VehicleCapacityCost(),
        TravelTimeCost(weight=2),
        UnassignedVisitsCost(),
        TravelTimeCost(weight=3),
    ]
    raw = vrp.constraint_costs(_hand_plan(), picks)
    assert {key: entry["weight"] for key, entry in raw.items()} == {
        "vehicle_capacity_cost": 1.0,
        "travel_time_cost": 1.0,
        "travel_time_cost#2": 2.0,
        "travel_time_cost#3": 3.0,
        "unassigned_visits_cost": 1.0,
    }
    assert [key for key in raw if key.startswith("travel")] == [
        "travel_time_cost",
        "travel_time_cost#2",
        "travel_time_cost#3",
    ]
    expected = (-1, -8 * MEDIUM_UNIT - 6 * 900)
    assert score(raw, picks) == expected
    assert _zero_budget(picks) == expected


def test_a_repeated_medium_pick_adds_up():
    picks = [UnassignedVisitsCost(), UnassignedVisitsCost(weight=2)]
    assert score(vrp.constraint_costs(_hand_plan()), picks) == (0, -24 * MEDIUM_UNIT)
    assert _zero_budget(picks) == (0, -24 * MEDIUM_UNIT)


@pytest.mark.parametrize(
    ("pick", "expected"),
    [
        # Per vehicle; x is idle (raw 0) and the pool is no vehicle.
        (TravelTimeCost(offset=400), (0, -200.0)),
        (TravelTimeCost(offset=400, clip=False), (0, 300.0)),  # -100 + 200 - 400: x is rewarded too
        (TravelTimeCost(offset=700), (0, 0.0)),
        (TravelTimeCost(offset=-50), (0, -1000.0)),  # a negative offset adds to every non-zero vehicle
        (TravelTimeCost(offset=-50, clip=False), (0, -1050.0)),  # ...or to every vehicle
        (TravelTimeCost(offset=500, exponent=2), (0, -(100.0**2))),
        (TravelTimeCost(offset=400, exponent=3, clip=False), (0, -(-(100**3) + 200**3 - 400**3))),
        (VehicleCapacityCost(offset=-0.5), (-2, 0.0)),  # hard rounds per vehicle: 1.5 -> 2, the zeros stay 0
        # The literal formula with an offset is refused on hard; on soft it charges
        # (1 - 3) + (0 - 3) x 2 = -8 (a reward below 3) and 2 x (-0.5 - 1.5 x 2) = -7.
        (VehicleCapacityCost(level="soft", offset=3, clip=False), (0, 8.0)),
        (VehicleCapacityCost(level="soft", offset=1.5, clip=False, weight=2), (0, 7.0)),
        # The global's total (8 minutes) is shaped once: (8 - 2)^2, not (5 - 2)^2 + (3 - 2)^2.
        (UnassignedVisitsCost(offset=2, exponent=2), (0, -36 * MEDIUM_UNIT)),
        (UnassignedVisitsCost(offset=10, clip=False), (0, 2 * MEDIUM_UNIT)),  # medium folds into soft
        (UnassignedVisitsCost(offset=10, clip=False, level="soft"), (0, 2.0)),
        (UnassignedVisitsCost(offset=10, level="hard"), (0, 0.0)),  # the threshold on hard: nothing beyond 10
    ],
)
def test_offsets_by_hand_on_both_paths(pick, expected):
    """threshold sign(x) max(0, |x| - offset)^e and literal (x - offset)^e: Python mirror == engine == hand."""
    assert score(vrp.constraint_costs(_hand_plan()), [pick]) == expected
    raw = vrp.constraint_costs(_hand_plan(), [pick])
    entry = next(iter(raw.values()))
    assert (entry["offset"], entry["clip"]) == (float(pick.offset), pick.clip)
    assert score(raw, [pick]) == expected
    assert _zero_budget([pick]) == expected


def test_the_route_constraints_evaluate_the_vehicles_and_not_the_pool():
    """Every per-vehicle entry lists the vehicles as its "units"; the literal offset charges
    exactly those (3 x 2 soft on an all-zero max_stops_cost), never the pool's cell. The two
    costs of capacity dimensions and breaks evaluate only the vehicles that list them: none here."""
    raw = vrp.constraint_costs(_hand_plan())
    for name, entry in raw.items():
        if entry["global"]:
            assert "units" not in entry
        else:
            scoped = name in ("vehicle_capacities_cost", "vehicle_break_cost")
            assert entry["units"] == ([] if scoped else [0, 1, 2]), name
            assert len(entry["costs"]) == 4 and entry["costs"][3] == 0.0, name
    pick = MaxStopsCost(level="soft", offset=2, clip=False)  # refused on hard, its default
    assert raw["max_stops_cost"]["costs"] == [0.0, 0.0, 0.0, 0.0]
    assert score(raw, [pick]) == (0, 6.0)
    assert _zero_budget([pick]) == (0, 6.0)


def test_offset_zero_is_the_plain_shaping():
    """offset 0 is the plain shaping in both modes: a pick with offset 0 scores like one without it."""
    plain = [VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(exponent=2)]
    shifted = [
        VehicleCapacityCost(offset=0.0, clip=False),
        UnassignedVisitsCost(offset=0),
        TravelTimeCost(exponent=2, offset=0.0, clip=False),
    ]
    raw = vrp.constraint_costs(_hand_plan())
    assert score(raw, shifted) == score(raw, plain) == (-1, -8 * MEDIUM_UNIT - (300**2 + 600**2))
    assert _zero_budget(shifted) == _zero_budget(plain) == score(raw, plain)
    for entry in raw.values():
        assert (entry["offset"], entry["clip"]) == (0.0, True)


@pytest.mark.parametrize(
    "picks",
    [
        [VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(), TravelTimeCost(exponent=2, offset=1000)],
        [
            VehicleCapacityCost(),
            VehicleCapacityCost(level="soft", offset=1, clip=False, weight=2),
            VehicleCapacityCost(offset=1, weight=2),
            MaxEndTimeCost(),
            UnassignedVisitsCost(offset=5),
            UnassignedVisitsCost(weight=2, offset=20, clip=False),
            TravelTimeCost(offset=-100),
            LatencyCost(weight=1, offset=3000, clip=False),
        ],
    ],
    ids=["repeat", "repeat-and-offsets"],
)
def test_score_matches_the_engine_for_repeated_and_shifted_picks(picks):
    """A real solve under repeated, shifted picks: the Python re-pricing of its costs is its score."""
    plan = solve(picks)
    raw = vrp.constraint_costs(plan, picks)
    assert len(raw) == len(picks)
    python = score(raw, picks)
    assert python == _engine(plan.score)
    assert score(vrp.constraint_costs(plan), picks) == python  # the default costs score the repeats too


def test_naming_a_constraint_twice_scores_both_picks():
    """A constraint may be picked several times: each pick is scored on its own."""
    assert get_constraints([TravelTimeCost(), TravelTimeCost()]) == [TravelTimeCost(), TravelTimeCost()]
    picks = [VehicleCapacityCost(), TravelTimeCost(weight=10), TravelTimeCost()]
    assert _zero_budget(picks) == (-1, -(10 + 1) * 900.0)


# --- Levels: each pick, a repeat included, on the level it names --------------------


@pytest.mark.parametrize(
    ("picks", "expected"),
    [
        ([TravelTimeCost(level="medium")], (0, -900 * MEDIUM_UNIT)),
        ([TravelTimeCost(level=Level.HARD)], (-900, 0.0)),
        ([VehicleCapacityCost(level=Level.MEDIUM, weight=3)], (0, -3 * MEDIUM_UNIT)),  # weight in medium units
        ([VehicleCapacityCost(level="soft")], (0, -1.0)),
        ([UnassignedVisitsCost(level=Level.SOFT, weight=2)], (0, -16.0)),
        ([UnassignedVisitsCost(level="hard", offset=5)], (-3, 0.0)),
        # A repeat carries its own level and shaping: soft travel, medium beyond 400 s,
        # hard 2 x max(0, x - 400) per vehicle, and a literal copy 2 x (x - 400) per
        # vehicle, 2 x (-100 + 200 - 400) = -600, which may sit on soft but not on hard.
        (
            [
                TravelTimeCost(),
                TravelTimeCost(level="medium", offset=400),
                TravelTimeCost(level="hard", weight=2, offset=400),
                TravelTimeCost(level="soft", weight=2, offset=400, clip=False),
            ],
            (-400, -900 + 600 - 200 * MEDIUM_UNIT),
        ),
    ],
)
def test_levels_by_hand_on_both_paths(picks, expected):
    """A pick's level moves its term, with the weight in units of that level: engine == mirror == hand."""
    assert score(vrp.constraint_costs(_hand_plan()), picks) == expected
    raw = vrp.constraint_costs(_hand_plan(), picks)
    for pick, key in zip(picks, instance_keys(picks)):
        assert raw[key]["level"] == (pick.level or raw[key]["default_level"]), key
    assert score(raw, picks) == expected
    assert _zero_budget(picks) == expected


def test_a_repeat_is_checked_on_its_own_level():
    """The second pick's level is read and checked like the first's, on both paths."""
    pick = SimpleNamespace(name="travel_time_cost", weight=None, level="firm", exponent=1.0)
    with pytest.raises(ValueError, match="constraint 'travel_time_cost': level must be 'hard', 'medium' or 'soft'"):
        _zero_budget([TravelTimeCost(), pick])
    with pytest.raises(ValueError, match="constraint 'travel_time_cost': level must be 'hard', 'medium' or 'soft'"):
        score(vrp.constraint_costs(_hand_plan()), [TravelTimeCost(), pick])


# --- clip=False with an offset stays off the hard score ---------------------------

HARD_REFUSAL = (
    "constraint {q}: clip=False with a non-zero offset cannot be hard, because hard 0 must mean no "
    "violation; use clip=True (a threshold) or another level"
)


def _refusal(call):
    with pytest.raises(ValueError) as refused:
        call()
    return str(refused.value)


@pytest.mark.parametrize("offset", [3.0, -3.0])
@pytest.mark.parametrize(
    "pick",
    [
        lambda offset: VehicleCapacityCost(offset=offset, clip=False),  # the default level, hard
        lambda offset: VehicleCapacityCost(level="hard", offset=offset, clip=False),
        lambda offset: TravelTimeCost(level="hard", offset=offset, clip=False),
        lambda offset: UnassignedVisitsCost(level=Level.HARD, offset=offset, clip=False),  # a global
    ],
    ids=["capacity-default-hard", "capacity-level-hard", "travel-moved-to-hard", "unassigned-moved-to-hard"],
)
def test_the_literal_offset_is_refused_on_hard_on_every_path(pick, offset):
    """A positive offset would reward the vehicles below it, so one vehicle's spare capacity
    would cancel another's overload and an infeasible plan could score hard 0; a negative
    one would charge every vehicle, an idle one included. The engine (solve_with_constraints,
    constraint_costs) and the score() mirror refuse it with the same message; vehicle routing
    has no CP-SAT reference (benchmarks/vehicle-routing takes no picks)."""
    spec = pick(offset)
    message = HARD_REFUSAL.format(q=repr(spec.name))
    repeated = [type(spec)(), spec]  # a refused repeat next to its accepted first instance
    assert _refusal(lambda: solve([spec], seconds=0.1)) == message
    assert _refusal(lambda: _zero_budget(repeated)) == message
    assert _refusal(lambda: vrp.constraint_costs(_hand_plan(), [spec])) == message
    assert _refusal(lambda: vrp.constraint_costs(_hand_plan(), repeated)) == message
    assert _refusal(lambda: score(vrp.constraint_costs(_hand_plan()), [spec])) == message
    assert _refusal(lambda: score(vrp.constraint_costs(_hand_plan()), repeated)) == message


@pytest.mark.parametrize("offset", [3.0, -3.0])
def test_the_same_literal_pick_on_soft_is_accepted(offset):
    """(1 - offset) + (0 - offset) x 2 per vehicle, on soft, on every path; never the pool."""
    pick = VehicleCapacityCost(level="soft", offset=offset, clip=False)
    expected = (0, -(1 - offset + 2 * (0 - offset)))
    assert score(vrp.constraint_costs(_hand_plan()), [pick]) == expected
    raw = vrp.constraint_costs(_hand_plan(), [pick])
    assert (raw["vehicle_capacity_cost"]["level"], raw["vehicle_capacity_cost"]["clip"]) == ("soft", False)
    assert score(raw, [pick]) == expected
    assert _zero_budget([pick]) == expected
    # Medium folds into soft here, so it takes the literal formula too.
    medium = VehicleCapacityCost(level="medium", offset=offset, clip=False)
    assert score(vrp.constraint_costs(_hand_plan()), [medium]) == (0, expected[1] * MEDIUM_UNIT)
    assert _zero_budget([medium]) == (0, expected[1] * MEDIUM_UNIT)


@pytest.mark.parametrize(
    ("pick", "expected"),
    [
        (VehicleCapacityCost(offset=3.0), (0, 0.0)),  # clip=True on hard: a threshold
        (VehicleCapacityCost(offset=-3.0), (-4, 0.0)),  # 1 + 3 on the overloaded vehicle only
        (VehicleCapacityCost(clip=False), (-1, 0.0)),  # clip=False with offset 0: the plain shaping
        (VehicleCapacityCost(offset=0.0, clip=False), (-1, 0.0)),
    ],
)
def test_the_allowed_combinations_on_hard(pick, expected):
    assert score(vrp.constraint_costs(_hand_plan()), [pick]) == expected
    assert _zero_budget([pick]) == expected


def test_the_refusal_comes_after_every_knob_of_a_duck_typed_pick():
    """The engine checks once a pick's knobs are all re-stated: the level a pick moves to decides."""
    moved = SimpleNamespace(
        name="vehicle_capacity_cost", weight=None, level="soft", exponent=1.0, offset=3.0, clip=False
    )
    assert _zero_budget([moved]) == (0, 8.0)
    kept = SimpleNamespace(name="vehicle_capacity_cost", weight=None, level=None, exponent=1.0, offset=3.0, clip=False)
    message = HARD_REFUSAL.format(q="'vehicle_capacity_cost'")
    assert _refusal(lambda: _zero_budget([kept])) == message
    assert _refusal(lambda: score(vrp.constraint_costs(_hand_plan()), [kept])) == message


# --- Negative thresholds: a fixed charge per non-zero vehicle, computed exactly -----


def _random_plan(visit_count=40, vehicle_count=5, seed=11, min_load_ratio=0.0):
    """A seeded plan around Seoul: real-valued coordinates, so radii are real-valued meters,
    and with a min_load_ratio a real-valued utilization shortfall (capacity 24 x ratio)."""
    rng = random.Random(seed)
    locations = [
        vrp.Location(37.55 + rng.uniform(-0.02, 0.02), 126.98 + rng.uniform(-0.02, 0.02)) for _ in range(vehicle_count)
    ]
    visits = []
    for i in range(visit_count):
        locations.append(vrp.Location(37.45 + rng.uniform(0, 0.2), 126.85 + rng.uniform(0, 0.3)))
        due = rng.choice((12, 16, 20)) * 3600
        visits.append(vrp.Visit(f"C{i}", f"Customer {i}", vehicle_count + i, rng.randint(1, 4), 8 * 3600, due, 600))
    vehicles = [
        vrp.Vehicle(f"V{k}", 24, k, departure_time=7 * 3600, min_load_ratio=min_load_ratio)
        for k in range(vehicle_count)
    ]
    return vrp.VehicleRoutePlan("negative-thresholds", locations, vehicles, visits)


def _replacing(base, *picks):
    """`base` with each name's first pick replaced by the pick of that name in `picks`.

    Replacing, not appending: a second pick of a name is a second instance."""
    by_name = {pick.name: pick for pick in picks}
    chosen = [by_name.pop(spec.name, spec) for spec in base]
    return chosen + list(by_name.values())


# Whole seconds and integral weights: every contribution is a whole number, so the
# Python mirror reproduces the engine's levels exactly.
WHOLE_SECONDS = _replacing(
    get_constraints(),
    VehicleCapacityCost(offset=-0.5),  # hard: 0.5 extra per overloaded vehicle, rounded per vehicle
    UnassignedVisitsCost(offset=-1),
    TravelTimeCost(offset=-60),  # 60 s extra per vehicle that drives at all
    RouteDurationCost(weight=1, offset=-60),
    LatencyCost(weight=1, offset=-300),
) + [TravelTimeCost(exponent=2, offset=-30)]  # a second instance, appended on purpose
# Real-valued raw costs: the enclosing radius (meters) and the utilization shortfall
# (demand units below 24 x 0.55 = 13.2).
REAL_VALUED = _replacing(
    WHOLE_SECONDS,
    EnclosingCircleRadiusCost(weight=0.01, offset=-60),
    MinCapacityUtilizationCost(weight=1000, offset=-0.05),
)


@pytest.mark.parametrize("picks", [WHOLE_SECONDS, REAL_VALUED], ids=["whole-seconds", "real-valued"])
def test_a_long_solve_with_negative_thresholds_scores_exactly(picks):
    """The threshold with an offset < 0 jumps at 0 (0 for an idle vehicle, |offset| ** e for
    any other), so a rounding residue on a raw cost that should be 0 would be charged in
    full. The engine computes those raw costs exactly: after a long seeded solve the last
    on_new_best report (the incremental score of the best solution) is plan.score (a fresh
    recompute), and the Python re-pricing of constraint_costs() is that score."""
    reports = []
    plan = _random_plan(min_load_ratio=0.55 if picks is REAL_VALUED else 0.0)
    cfg = vrp.SolverConfig()
    cfg.stop.time_limit_seconds = 60
    cfg.stop.step_limit = 15_000
    cfg.run.random_seed = 5
    cfg.run.on_new_best = lambda _step, best: reports.append((best.hard, best.medium, best.soft))
    vrp.Solver(cfg).solve_with_constraints(plan, picks)
    final = (plan.score.hard, plan.score.medium, plan.score.soft)
    assert len(reports) > 1 and reports[-1] == final
    python = score(vrp.constraint_costs(plan, picks), picks)
    assert score(vrp.constraint_costs(plan), picks) == python  # the default costs say the same
    if picks is WHOLE_SECONDS:
        assert python == _engine(plan.score)
    else:
        # plan.score rounds its soft level to a whole number; the mirror keeps the fraction.
        assert python.hard == plan.score.hard
        assert abs(python.soft - _engine(plan.score)[1]) <= 0.5 + 1e-3
