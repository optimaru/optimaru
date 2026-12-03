"""Two built-in use cases rebuilt as generic models score the same as the built-in ones.

The models are those of examples/modeling.ipynb and docs/modeling.md: a knapsack
(`optimaru.knapsack`) as an assignment model, and a capacitated vehicle routing problem
(`optimaru.vehicle_routing`, capacities and driving time only) as a list model.
"""

import random

import pytest

pytest.importorskip("optimaru.modeling._engine", reason="the modeling extension is not built")

from optimaru import modeling as om  # noqa: E402


def knapsack_model(weights, values, capacity) -> om.AssignmentModel:
    model = om.AssignmentModel(entities=len(weights), values=2)  # 1 = selected

    @model.constraint(level="hard")
    def knapsack_capacity_cost(value, items):
        return max(0, sum(weights[i] for i in items) - capacity) if value == 1 else 0

    @model.constraint(level="soft")
    def selected_value_cost(value, items):
        return -sum(values[i] for i in items) if value == 1 else 0

    return model


def cvrp_model(demands, capacity, vehicles, durations) -> om.ListModel:
    """Location 0 is the depot, location i + 1 visit i. A visit left out costs 1 medium, as one
    with an unassigned penalty of 1 minute does in vehicle routing."""
    model = om.ListModel(
        lists=vehicles,
        elements=len(demands),
        allow_unassigned=True,
        distance=lambda a, b: durations[a + 1][b + 1],
    )

    @model.constraint(level="hard")
    def vehicle_capacity_cost(vehicle, visits):
        return max(0, sum(demands[v] for v in visits) - capacity)

    @model.constraint(level="soft")
    def travel_time_cost(vehicle, visits):
        stops = [0, *(v + 1 for v in visits), 0]
        return sum(durations[a][b] for a, b in zip(stops, stops[1:]))

    return model


def test_the_knapsack_model_scores_as_the_use_case():
    knapsack = pytest.importorskip("optimaru.knapsack")
    rng = random.Random(7)
    weights = [rng.randint(1, 30) for _ in range(25)]
    values = [rng.randint(1, 40) for _ in range(25)]
    capacity = 150
    model = knapsack_model(weights, values, capacity)
    items = [knapsack.Item(f"i{i}", w, v) for i, (w, v) in enumerate(zip(weights, values))]
    for _ in range(50):
        selected = [rng.randint(0, 1) for _ in weights]
        problem = knapsack.KnapsackProblem(capacity, items)
        problem.set_assignment(selected)
        built_in = knapsack.calculate_score(problem)
        assert om.calculate_score(model, selected) == om.Score(built_in.hard, 0.0, built_in.soft)


def random_cvrp(rng, visits=12, vehicles=3):
    points = [(rng.uniform(0, 100), rng.uniform(0, 100)) for _ in range(visits + 1)]
    durations = [[round(((ax - bx) ** 2 + (ay - by) ** 2) ** 0.5 * 10) for bx, by in points] for ax, ay in points]
    demands = [rng.randint(1, 9) for _ in range(visits)]
    return points, durations, demands, vehicles


def vrp_plan(vrp, points, durations, demands, vehicles, capacity):
    locations = [vrp.Location(0.0, 0.0) for _ in points]
    visits = [
        vrp.Visit(f"v{i}", f"v{i}", i + 1, d, 0, 10**7, 0, unassigned_penalty_minutes=1) for i, d in enumerate(demands)
    ]
    fleet = [vrp.Vehicle(f"k{k}", capacity, 0, end_location_index=0) for k in range(vehicles)]  # back to the depot
    return vrp.VehicleRoutePlan("cvrp", locations, fleet, visits, durations=[durations])


def test_the_cvrp_model_scores_as_vehicle_routing():
    vrp = pytest.importorskip("optimaru.vehicle_routing")
    rng = random.Random(11)
    points, durations, demands, vehicles = random_cvrp(rng)
    capacity = 25
    model = cvrp_model(demands, capacity, vehicles, durations)
    for _ in range(30):
        order = list(range(len(demands)))
        rng.shuffle(order)
        order = order[: rng.randint(len(order) - 3, len(order))]  # up to three left out
        cuts = sorted(rng.sample(range(len(order) + 1), vehicles - 1))
        routes = [order[a:b] for a, b in zip([0, *cuts], [*cuts, len(order)])]
        plan = vrp_plan(vrp, points, durations, demands, vehicles, capacity)
        for vehicle, route in zip(plan.vehicles, routes):
            vehicle.visit_indices = route
        built_in = vrp.calculate_score(plan)
        assert om.calculate_score(model, routes) == om.Score(built_in.hard, built_in.medium, built_in.soft)


def test_a_solved_generic_cvrp_is_feasible_and_scores_as_vehicle_routing():
    vrp = pytest.importorskip("optimaru.vehicle_routing")
    rng = random.Random(5)
    points, durations, demands, vehicles = random_cvrp(rng, visits=10, vehicles=3)
    model = cvrp_model(demands, 25, vehicles, durations)
    config = om.SolverConfig()
    config.stop.step_limit = 3000
    solution = om.solve(model, config=config)
    assert (solution.score.hard, solution.score.medium, solution.unassigned) == (0, 0, [])
    plan = vrp_plan(vrp, points, durations, demands, vehicles, 25)
    for vehicle, route in zip(plan.vehicles, solution.lists):
        vehicle.visit_indices = route
    built_in = vrp.calculate_score(plan)
    assert solution.score == om.Score(built_in.hard, built_in.medium, built_in.soft)
