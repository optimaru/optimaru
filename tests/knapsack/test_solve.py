"""knapsack.solve / Solver / SolverConfig — the engine surface shared with the other C++ packages."""

import json
import time
from pathlib import Path

import pytest

from optimaru import knapsack
from optimaru.knapsack.constraints import get_constraints
from optimaru.knapsack.models import KnapsackProblemModel

from .._picks import only
from .._settings import set_setting

FIXTURES = Path(__file__).parent / "fixtures"


# Also the small problem of tests/_problems.py.
def demo() -> KnapsackProblemModel:
    return KnapsackProblemModel.model_validate(json.loads((FIXTURES / "web_demo.json").read_text()))


def steps(count: int, seed: int = 1) -> knapsack.SolverConfig:
    config = knapsack.SolverConfig()
    config.stop.step_limit = count
    config.run.random_seed = seed
    return config


def test_solver_config_defaults():
    config = knapsack.SolverConfig()
    assert config.stop.time_limit_seconds == 30.0
    assert (config.stop.step_limit, config.stop.unimproved_step_limit) == (0, 0)
    assert (config.run.random_seed, config.run.parallel_solver_count, config.acceptance.late_acceptance_size) == (
        0,
        1,
        0,
    )
    assert (config.moves.change_weight, config.moves.swap_weight) == (0.5, 0.5)
    assert config.perturbation.enabled is True
    assert config.strategies.ruin_recreate_weight == 0.05
    assert (config.strategies.descent_weight, config.selection.nearby_probability) == (0.0, 0.0)
    assert config.custom_moves.core_repack is True
    assert config.run.full_assert is False
    assert config.run.on_new_best is None


@pytest.mark.parametrize(
    "attribute, value",
    [
        ("stop.time_limit_seconds", -1.0),
        ("stop.unimproved_time_limit_seconds", -1.0),
        ("run.parallel_solver_count", 0),
        ("acceptance.late_acceptance_size", -1),
        ("ruin_recreate.rewards", [1.0, 2.0]),
    ],
)
def test_solver_config_refuses_invalid_values(attribute, value):
    config = knapsack.SolverConfig()
    with pytest.raises(ValueError):
        set_setting(config, attribute, value)


def test_unknown_config_knobs_are_refused():
    """SolverConfig carries the engine's knobs only."""
    config = knapsack.SolverConfig()
    for unknown in ("max_iterations", "stagnation_limit", "temperature", "cooling_rate"):
        assert not hasattr(config, unknown)
        with pytest.raises(AttributeError):
            setattr(config, unknown, 1)
    with pytest.raises(TypeError):
        knapsack.SolverConfig(max_iterations=0)


def test_solve_on_the_engine_object_and_on_the_model_agree():
    core = demo().to_core()
    problem = demo()
    before = problem.model_dump()
    assert knapsack.solve(core, config=steps(3000, seed=7)) is core  # the engine object is solved in place
    model = knapsack.solve(problem, config=steps(3000, seed=7))
    assert isinstance(model, KnapsackProblemModel) and model is not problem
    assert problem.model_dump() == before  # the model passed in stays the problem it was
    assert isinstance(core.score, knapsack.Score)
    assert (core.score.hard, core.score.soft) == (model.score_hard, model.score_soft)
    assert [item.selected for item in model.items] == [value == 1 for value in core.assignment()]
    assert (model.total_weight, model.total_value) == (core.total_weight(), core.total_value())


def test_the_web_demo_solves_to_a_feasible_selection():
    model = knapsack.solve(demo(), time_limit_seconds=1.0, random_seed=1)
    assert model.score_hard >= 0  # feasible
    assert model.total_weight <= model.capacity
    chosen = {item.id for item in model.items if item.selected}
    assert "first-aid" in chosen
    assert not {"tent", "drone"} <= chosen
    assert "drone" not in chosen or "battery" in chosen
    assert ("camera" in chosen) + 2 * ("drone" in chosen) <= 2  # fragile_slots capacity 2
    assert model.score_soft == model.total_value


def test_a_step_limit_reproduces_the_same_solve():
    first = demo().to_core()
    second = demo().to_core()
    knapsack.solve(first, config=steps(2000, seed=11))
    knapsack.solve(second, config=steps(2000, seed=11))
    assert first.assignment() == second.assignment()
    assert (first.score.hard, first.score.soft) == (second.score.hard, second.score.soft)


def test_keyword_arguments_override_the_config():
    config = steps(100, seed=5)
    calls = []
    knapsack.solve(
        demo(),
        time_limit_seconds=2.0,
        random_seed=9,
        parallel_solver_count=2,
        on_new_best=lambda step, score: calls.append((step, score.hard, score.soft)),
        config=config,
    )
    # The overrides applied (on_new_best fired) to a copy: the caller's config is unchanged.
    assert calls and all(isinstance(step, int) for step, _, _ in calls)
    assert (config.stop.time_limit_seconds, config.run.random_seed, config.run.parallel_solver_count) == (30.0, 5, 1)
    assert config.stop.step_limit == 100 and config.run.on_new_best is None


def test_stop_at_first_feasible_leaves_the_callers_config_alone():
    config = knapsack.SolverConfig()
    before = config.stop.target_score
    knapsack.solve(demo(), time_limit_seconds=5.0, stop_at_first_feasible=True, config=config)
    assert config.stop.target_score == before  # the score limit went to a copy


def test_core_repack_moves_round_trips_and_solves():
    config = steps(20_000)
    config.custom_moves.core_repack = False
    assert config.custom_moves.core_repack is False
    core = demo().to_core()
    knapsack.solve(core, config=config)
    without = (core.score.hard, core.score.soft)
    core = demo().to_core()
    knapsack.solve(core, config=steps(20_000))
    # The demo is small enough for the built-in moves: the same optimum either way.
    assert without == (core.score.hard, core.score.soft) and core.score.hard == 0


def test_multi_start_returns_a_consistent_best():
    core = demo().to_core()
    knapsack.solve(core, time_limit_seconds=0.3, random_seed=1, parallel_solver_count=4)
    fresh = demo().to_core()
    fresh.set_assignment(core.assignment())
    rescored = knapsack.calculate_score(fresh)
    assert (core.score.hard, core.score.soft) == (rescored.hard, rescored.soft)


def test_full_assert_solves_without_corruption():
    config = steps(3000, seed=3)
    config.run.full_assert = True
    config.perturbation.unimproved_steps = 100
    core = demo().to_core()
    knapsack.Solver(config).solve(core)
    plugin = demo().to_core()
    knapsack.Solver(config).solve_with_constraints(plugin, get_constraints())
    assert core.score.is_feasible() and plugin.score.is_feasible()


def test_the_constraints_path_scores_with_the_picks():
    core = demo().to_core()
    knapsack.Solver(steps(2000)).solve_with_constraints(core, get_constraints())
    default = knapsack.calculate_score(core)
    assert (core.score.hard, core.score.soft) == (default.hard, default.soft)


def test_zero_budget_returns_the_greedy_construction():
    model = knapsack.solve(demo(), time_limit_seconds=0)
    core = demo().to_core()
    greedy = knapsack._core.greedy_selection(core, [-1] * core.item_count())
    assert [item.selected for item in model.items] == greedy


def test_calculate_score_fills_the_model():
    model = demo()
    for item in model.items:
        item.selected = item.id in {"laptop", "first-aid"}
    result = knapsack.calculate_score(model)
    assert (result.hard, result.soft) == (0, 53.0)
    assert (model.total_weight, model.total_value, model.score_hard, model.score_soft) == (24, 53, 0, 53.0)
    picked = knapsack.calculate_score(model, only(get_constraints(), "selected_value_cost"))
    assert picked == (0, 53.0) and isinstance(picked, tuple)


def test_an_empty_problem_solves():
    core = knapsack.KnapsackProblem(5, [])
    score = knapsack.solve(core, time_limit_seconds=1).score
    assert (score.hard, score.soft) == (0, 0.0)


def test_inputs_of_the_wrong_type_are_refused():
    with pytest.raises(TypeError, match="KnapsackProblemModel or a KnapsackProblem"):
        knapsack.solve({"capacity": 1, "items": []})
    with pytest.raises(TypeError):
        knapsack.constraint_costs([])


def _boom(_step, _score):
    raise RuntimeError("boom")


def test_a_raising_on_new_best_raises_from_a_multi_start_solve():
    """Two parallel starts: the callback's exception reaches Python instead of aborting the process,
    and the other start stops at once instead of running out its 10 s budget."""
    started = time.monotonic()
    with pytest.raises(RuntimeError, match="boom"):
        knapsack.solve(
            demo(),
            time_limit_seconds=10.0,
            parallel_solver_count=2,
            on_new_best=_boom,
        )
    assert time.monotonic() - started < 8.0


def test_a_worker_thread_that_cannot_start_raises_instead_of_aborting():
    """Creating worker thread 1 fails (std::system_error, injected through the module's test
    seam): the worker already running is stopped and joined, and the error reaches the caller
    at once. A joinable std::thread destroyed on that path would call std::terminate."""
    from optimaru.knapsack import _core

    _core._fail_worker_thread_start(1)
    try:
        started = time.monotonic()
        with pytest.raises(RuntimeError, match="injected worker thread creation failure"):
            knapsack.solve(demo(), time_limit_seconds=30.0, parallel_solver_count=4)
        assert time.monotonic() - started < 10.0
    finally:
        _core._fail_worker_thread_start(-1)


def test_stop_at_first_feasible_has_no_soft_floor(monkeypatch):
    """stop_at_first_feasible hands the engine best_score_limit (0, -inf): only the hard level
    is compared, so no soft score, however low, misses the stop. A finite limit such as
    (0, -1e18) would never be reached by a soft score below -1e18. A soft score that low cannot
    be built here (its only default soft term is a reward (selected_value_cost)), so the limit
    itself is checked; the stop is exercised end to end
    in the other packages' tests."""
    import optimaru.knapsack as package

    seen = []

    class Captured(Exception):
        pass

    class Capture:
        def __init__(self, cfg):
            seen.append(cfg.stop.target_score)
            raise Captured

    monkeypatch.setattr(package, "Solver", Capture)
    with pytest.raises(Captured):
        package.solve(demo(), stop_at_first_feasible=True)
    assert seen == [(0, float("-inf"))]
