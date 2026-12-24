"""optimaru.modeling: models, constraints, scenarios and the entry points, on small problems."""

import math
import random

import pytest

from .._build import use_case_module

om = use_case_module("modeling")

from optimaru import _api  # noqa: E402
from optimaru.modeling import _engine  # noqa: E402


def steps(count: int, seed: int = 0) -> om.SolverConfig:
    config = om.SolverConfig()
    config.stop.step_limit = count
    config.run.random_seed = seed
    return config


def knapsack(weights, values, capacity) -> om.AssignmentModel:
    model = om.AssignmentModel(entities=len(weights), values=2)

    @model.constraint(level="hard")
    def capacity_cost(value, items):
        return max(0, sum(weights[i] for i in items) - capacity) if value == 1 else 0

    @model.constraint(level="soft")
    def value_cost(value, items):
        return -sum(values[i] for i in items) if value == 1 else 0

    return model


# -- assignment ----------------------------------------------------------------------------


def test_a_small_knapsack_is_solved_to_its_optimum():
    weights, values, capacity = [4, 3, 5, 2, 6], [10, 7, 12, 3, 13], 11
    solution = om.solve(knapsack(weights, values, capacity), config=steps(3000))
    best = max(
        sum(v for v, x in zip(values, pick) if x)
        for pick in ([(mask >> i) & 1 for i in range(5)] for mask in range(32))
        if sum(w for w, x in zip(weights, pick) if x) <= capacity
    )
    assert solution.score == om.Score(0, 0.0, float(best))
    assert solution.score.feasible
    assert om.calculate_score(knapsack(weights, values, capacity), solution) == solution.score


def test_calculate_score_and_constraint_costs_read_the_solution():
    model = knapsack([4, 3, 5], [10, 7, 12], 6)
    assert om.calculate_score(model, [1, 1, 0]) == om.Score(-1, 0.0, 17.0)
    costs = om.constraint_costs(model, [1, 1, 0])
    assert list(costs) == ["capacity_cost", "value_cost"]
    assert costs["capacity_cost"] == {
        "level": "hard",
        "weight": 1.0,
        "global": False,
        "costs": [0.0, 1.0],
        "total": 1.0,
    }
    assert costs["value_cost"]["costs"] == [0.0, -17.0]
    assert costs["value_cost"]["total"] == -17.0
    assert om.calculate_score(model, {0: 1, 1: 0, 2: 1}) == om.Score(-3, 0.0, 22.0)


def test_weights_and_levels_shape_the_score():
    model = om.AssignmentModel(entities=3, values=3)
    model.constraint(lambda v, members: len(members) if v == 0 else 0, name="avoid_zero", level="medium", weight=2.5)
    model.constraint(lambda v, members: 3 * len(members), name="spread", level="soft", weight=0.5)
    assert om.calculate_score(model, [0, 0, 1]) == om.Score(0, -5.0, -4.5)


def test_unassigned_entities_cost_their_penalty():
    model = om.AssignmentModel(entities=3, values=1, allow_unassigned=True, unassigned_penalties=[1, 2, 4])
    model.constraint(lambda v, members: max(0, len(members) - 1), name="one_slot", level="hard")
    assert om.calculate_score(model, [0, None, None]) == om.Score(0, -6.0, 0.0)
    solution = om.solve(model, config=steps(500))
    assert solution.score == om.Score(0, -3.0, 0.0)
    assert solution.values == [None, None, 0] and solution.unassigned == [0, 1]
    assert om.constraint_costs(model, solution)["unassigned"]["costs"] == [3.0]
    with pytest.raises(ValueError, match="no value"):
        om.calculate_score(knapsack([1], [1], 1), [None])


def test_pinned_entities_keep_their_value():
    model = knapsack([4, 3, 5, 2], [10, 7, 12, 3], 9)
    model.pinned = [3]
    solution = om.solve(model, config=steps(2000), initial_solution=[None, None, None, 1])
    assert solution.values[3] == 1
    with pytest.raises(ValueError, match="pinned"):
        om.solve(model, config=steps(10))


def test_a_global_constraint_sees_every_value():
    seen = []
    model = om.AssignmentModel(entities=4, values=3)

    @model.constraint(scope="global", level="soft")
    def balance(values):
        seen.append(list(values))
        counts = [values.count(v) for v in range(3)]
        return max(counts) - min(counts)

    assert om.calculate_score(model, [0, 0, 0, 1]) == om.Score(0, 0.0, -3.0)
    assert seen[-1] == [0, 0, 0, 1]
    solution = om.solve(model, config=steps(500))
    assert solution.score == om.Score(0, 0.0, -1.0)


def test_on_new_best_gets_three_levels_and_improves():
    reported = []
    om.solve(
        knapsack([4, 3, 5, 2], [10, 7, 12, 3], 9), config=steps(500), on_new_best=lambda s, sc: reported.append(sc)
    )
    assert reported and all(isinstance(score, om.Score) for score in reported)
    assert reported == sorted(reported)


def test_full_assert_checks_every_move():
    model = knapsack([4, 3, 5, 2, 6, 1], [10, 7, 12, 3, 13, 1], 11)
    om.solve(model, config=steps(300), full_assert=True)


def test_a_seeded_solve_is_repeatable():
    rng = random.Random(3)
    weights = [rng.randint(1, 20) for _ in range(30)]
    values = [rng.randint(1, 30) for _ in range(30)]
    first = om.solve(knapsack(weights, values, 100), config=steps(2000, seed=5))
    second = om.solve(knapsack(weights, values, 100), config=steps(2000, seed=5))
    assert first == second


# -- lists ---------------------------------------------------------------------------------


def tsp_like(points):
    def dist(a, b):
        return math.dist(points[a], points[b])

    model = om.ListModel(lists=2, elements=len(points), distance=dist)

    @model.constraint(level="soft")
    def length(route, elements):
        stops = [(0.0, 0.0), *(points[e] for e in elements), (0.0, 0.0)]
        return sum(math.dist(a, b) for a, b in zip(stops, stops[1:]))

    @model.constraint(level="hard")
    def at_most_four(route, elements):
        return max(0, len(elements) - 4)

    return model


def test_a_list_model_routes_every_element():
    points = [(1, 0), (2, 0), (3, 0), (-1, 0), (-2, 0), (-3, 0)]
    model = tsp_like(points)
    solution = om.solve(model, config=steps(3000))
    assert sorted(e for route in solution.lists for e in route) == list(range(6))
    assert solution.score.hard == 0
    assert solution.score.soft == pytest.approx(-12.0)
    assert om.calculate_score(model, solution) == solution.score
    assert om.constraint_costs(model, solution)["length"]["costs"] == pytest.approx([6.0, 6.0])


def test_list_models_keep_the_preview_paths_exact():
    rng = random.Random(1)
    points = [(rng.uniform(-5, 5), rng.uniform(-5, 5)) for _ in range(12)]
    model = tsp_like(points)
    config = steps(300)
    config.strategies.iterated_local_search_weight = 0.2
    config.strategies.iterated_local_search_max_evaluations = 500
    config.strategies.descent_weight = 0.1
    om.solve(model, config=config, full_assert=True)


def test_unassigned_elements_go_to_the_pool():
    model = om.ListModel(lists=1, elements=3, allow_unassigned=True, unassigned_level="soft", unassigned_weight=10)
    model.constraint(lambda route, elements: max(0, len(elements) - 2), name="two_per_list", level="hard")
    assert om.calculate_score(model, [[0]]) == om.Score(0, 0.0, -20.0)
    solution = om.solve(model, config=steps(300))
    assert solution.score == om.Score(0, 0.0, -10.0)
    assert len(solution.unassigned) == 1 and len(solution.lists[0]) == 2
    with pytest.raises(ValueError, match="more than one place"):
        om.calculate_score(model, [[0, 0]])


def test_a_warm_start_is_kept_with_no_search():
    points = [(1, 0), (2, 0), (-1, 0)]
    model = tsp_like(points)
    solution = om.solve(model, time_limit_seconds=0, initial_solution=[[2, 1, 0], []])
    assert solution.lists == [[2, 1, 0], []]


# -- scenarios -----------------------------------------------------------------------------


@pytest.mark.parametrize(
    "risk, expected",
    [
        (om.expected(), 5.5),
        (om.worst_case(), 10.0),
        (om.quantile(0.9), 9.0),
        (om.cvar(0.9), 10.0),
        (om.cvar(0.8), 9.5),
        (om.cvar(0.85), 9.0 + 1.0 / 1.5),
        (om.cvar(0.0), 5.5),
    ],
)
def test_risk_measures(risk, expected):
    totals = [7, 1, 10, 3, 5, 2, 9, 4, 8, 6]
    assert om.risk_value(risk, totals) == pytest.approx(expected)
    assert _engine.risk_value(risk.kind, risk.alpha, totals) == pytest.approx(expected)


def test_risk_measures_refuse_bad_alphas():
    with pytest.raises(ValueError, match="alpha"):
        om.cvar(1.0)
    with pytest.raises(ValueError, match="alpha"):
        om.quantile(-0.1)


def test_a_scenario_constraint_aggregates_the_per_scenario_totals():
    # Two lists; the cost of a list in scenario s is len(list) * factor[s]: the totals per
    # scenario are 3 * factor[s] whatever the split.
    factors = [1.0, 2.0, 5.0, 10.0]
    for risk in (om.expected(), om.cvar(0.5), om.worst_case(), om.quantile(0.5)):
        model = om.ListModel(lists=2, elements=3, scenarios=factors)
        model.constraint(lambda route, elements, factor: len(elements) * factor, name="load", risk=risk)
        score = om.calculate_score(model, [[0, 1], [2]])
        assert score.soft == pytest.approx(-om.risk_value(risk, [3 * f for f in factors]))


def test_risk_is_measured_on_the_solution_not_per_unit():
    # Unit 0 is bad in scenario 0, unit 1 in scenario 1: per scenario the total is 10, so the
    # worst case is 10 (a per-unit worst case would say 20).
    model = om.ListModel(lists=2, elements=2, scenarios=[0, 1])
    model.constraint(lambda route, elements, s: 10.0 if route == s else 0.0, name="bad", risk=om.worst_case())
    assert om.calculate_score(model, [[0], [1]]).soft == -10.0


def test_batched_scenario_constraints_match_the_per_scenario_form():
    scenarios = [0.5, 1.0, 1.5, 4.0]
    plain = om.ListModel(lists=2, elements=4, scenarios=scenarios)
    plain.constraint(lambda r, el, f: sum(el) * f, name="c", risk=om.cvar(0.6))
    batched = om.ListModel(lists=2, elements=4, scenarios=scenarios)
    batched.constraint(lambda r, el: [sum(el) * f for f in scenarios], name="c", risk=om.cvar(0.6), batch=True)
    lists = [[0, 3], [1, 2]]
    assert om.calculate_score(plain, lists) == om.calculate_score(batched, lists)
    wrong = om.ListModel(lists=2, elements=4, scenarios=scenarios)
    wrong.constraint(lambda r, el: [0.0], name="c", risk=om.expected(), batch=True)
    with pytest.raises(ValueError, match="one cost per scenario"):
        om.calculate_score(wrong, lists)


def test_a_global_scenario_constraint():
    model = om.AssignmentModel(entities=3, values=2, scenarios=[1, 2, 3])
    model.constraint(lambda values, s: s * values.count(1), name="ones", scope="global", risk=om.worst_case())
    assert om.calculate_score(model, [1, 1, 0]).soft == -6.0
    assert om.solve(model, config=steps(200)).score.soft == 0.0


def test_stochastic_routing_solves_with_full_assert():
    rng = random.Random(4)
    points = [(rng.uniform(-5, 5), rng.uniform(-5, 5)) for _ in range(8)]
    scenarios = [[rng.uniform(0.8, 1.6) for _ in range(8)] for _ in range(6)]
    model = om.ListModel(lists=2, elements=8, scenarios=scenarios)

    @model.constraint(level="soft", risk=om.cvar(0.8))
    def lateness(route, elements, slow):
        clock = 0.0
        late = 0.0
        here = (0.0, 0.0)
        for e in elements:
            clock += math.dist(here, points[e]) * slow[e]
            here = points[e]
            late += max(0.0, clock - 10.0)
        return late

    config = steps(1500)
    config.strategies.iterated_local_search_weight = 0.1
    om.solve(model, config=config, full_assert=True)


# -- refusals ------------------------------------------------------------------------------


def test_bad_constraints_are_refused():
    model = om.AssignmentModel(entities=2, values=2)
    model.constraint(lambda v, m: 0, name="a")
    with pytest.raises(ValueError, match="taken"):
        model.constraint(lambda v, m: 0, name="a")
    with pytest.raises(ValueError, match="taken"):
        model.constraint(lambda v, m: 0, name="unassigned")
    with pytest.raises(ValueError, match="level"):
        model.constraint(lambda v, m: 0, name="b", level="urgent")
    with pytest.raises(ValueError, match="weight"):
        model.constraint(lambda v, m: 0, name="b", weight=-1)
    with pytest.raises(ValueError, match="batch"):
        model.constraint(lambda v, m: 0, name="b", batch=True)
    model.constraint(lambda v, m: 0, name="c", risk=om.expected())
    with pytest.raises(ValueError, match="no scenarios"):
        om.calculate_score(model, [0, 1])


def test_bad_costs_are_refused():
    model = om.AssignmentModel(entities=2, values=2)
    model.constraint(lambda v, m: -1.0 if m else 0.0, name="negative_hard", level="hard")
    with pytest.raises(ValueError, match="hard cost must be 0 or more"):
        om.calculate_score(model, [0, 1])
    model = om.AssignmentModel(entities=2, values=2)
    model.constraint(lambda v, m: math.nan, name="nan")
    with pytest.raises(ValueError, match="finite"):
        om.calculate_score(model, [0, 1])
    model = om.AssignmentModel(entities=2, values=2)
    model.constraint(lambda v, m: "cheap", name="text")
    with pytest.raises(TypeError):
        om.calculate_score(model, [0, 1])


def test_an_exception_in_a_constraint_reaches_the_caller():
    model = om.AssignmentModel(entities=2, values=2)

    def broken(value, members):
        raise KeyError("no such item")

    model.constraint(broken)
    with pytest.raises(KeyError, match="no such item"):
        om.solve(model, config=steps(10))


def test_parallel_starts_are_refused_when_the_functions_run_in_python():
    with pytest.raises(ValueError, match="single-start"):
        om.solve(knapsack([1], [1], 1), config=steps(10), parallel_solver_count=2, compile=False)


def test_the_api_is_refused(monkeypatch):
    monkeypatch.setattr(_api, "_state", (True, "om_test_key", None))
    with pytest.raises(ValueError, match="cannot be sent to the optimaru API"):
        om.solve(knapsack([1], [1], 1), config=steps(10))


def test_solver_config_is_grouped():
    config = om.SolverConfig()
    assert config.stop.time_limit_seconds == 30.0
    assert (config.moves.change_weight, config.moves.relocate_weight) == (0.75, 0.5)
    assert config.perturbation.enabled is True
    assert config.strategies.iterated_local_search_weight == 0.0
    assert config.acceptance.rule == om.AcceptorType.LATE_ACCEPTANCE


def test_a_fractional_hard_cost_counts_as_a_violation():
    model = om.AssignmentModel(entities=2, values=2)
    model.constraint(lambda v, m: 0.3 * len(m) if v == 1 else 0.0, name="overload", level="hard")
    assert om.calculate_score(model, [1, 0]) == om.Score(-1, 0.0, 0.0)
    assert om.calculate_score(model, [0, 0]).feasible
    with pytest.raises(ValueError, match="whole number"):
        model.constraint(lambda v, m: 0, name="half", level="hard", weight=0.5)
    with pytest.raises(ValueError, match="whole-number"):
        om.AssignmentModel(
            entities=1, values=1, allow_unassigned=True, unassigned_level="hard", unassigned_penalties=[0.5]
        )


def test_a_quantile_rank_is_exact_for_decimal_alphas():
    totals = list(range(1, 101))
    assert om.risk_value(om.quantile(0.07), totals) == 7.0
    assert _engine.risk_value("quantile", 0.07, totals) == 7.0


def test_a_unit_scenario_constraint_reports_its_scope():
    model = om.ListModel(lists=2, elements=2, scenarios=[1, 2])
    model.constraint(lambda r, el, s: s * len(el), name="load", risk=om.worst_case())
    costs = om.constraint_costs(model, [[0], [1]])["load"]
    assert (costs["global"], costs["costs"]) == (False, [4.0])


@pytest.mark.parametrize("seed", range(3))
@pytest.mark.parametrize("shape", ["values", "lists"])
def test_full_assert_accepts_fractional_medium_costs_that_cancel(shape, seed):
    # The medium level folds into the engine's soft level by 1e9: what is left of 200.1 - 200.1
    # was reported as a score corruption next to a total of 0.
    rng = random.Random(seed)
    size = [rng.randint(1, 900) / 7 for _ in range(14)]
    options = {"allow_unassigned": True, "unassigned_penalties": size}
    if shape == "values":
        model = om.AssignmentModel(entities=14, values=3, **options)
    else:
        model = om.ListModel(lists=3, elements=14, **options)
    side = [1, -1, 0]
    model.constraint(lambda u, m: side[u] * sum(size[i] for i in m) if len(m) != 4 else 0, name="sides", level="medium")
    model.constraint(lambda u, m: abs(len(m) - 5), name="even", level="hard")
    solution = om.solve(model, config=steps(1500, seed), full_assert=True)
    assert om.calculate_score(model, solution).medium == pytest.approx(solution.score.medium)


def test_full_assert_still_finds_a_cost_that_changes():
    calls = iter(range(10**9))
    model = om.AssignmentModel(entities=6, values=2, allow_unassigned=True, unassigned_penalties=[0.1] * 6)
    model.constraint(lambda u, m: 0.3 * len(m), name="load", level="medium")
    model.constraint(lambda u, m: next(calls) % 3, name="drifts")
    with pytest.raises(RuntimeError, match="Score corruption"):
        om.solve(model, config=steps(500), full_assert=True)
