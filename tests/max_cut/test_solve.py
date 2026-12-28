"""max_cut.solve / Solver / SolverConfig — the engine surface shared with the other C++ packages."""

import json
from dataclasses import replace
from pathlib import Path

import pytest

from optimaru import max_cut
from optimaru.max_cut.constraints import get_constraints, partition_size_bounds_cost
from optimaru.max_cut.models import MaxCutProblemModel

from .._picks import only, replace_default
from .._settings import set_setting

FIXTURES = Path(__file__).parent / "fixtures"


# Also the small problem of tests/_problems.py.
def demo() -> MaxCutProblemModel:
    return MaxCutProblemModel.model_validate(json.loads((FIXTURES / "web_demo.json").read_text()))


def steps(count: int, seed: int = 1) -> max_cut.SolverConfig:
    config = max_cut.SolverConfig()
    config.stop.step_limit = count
    config.run.random_seed = seed
    return config


@pytest.mark.parametrize("seed", range(3))
def test_a_perturbation_leaves_the_local_optimum_of_a_small_graph(seed):
    # No move of one or two nodes improves the cut of 30, and 30 % of 6 nodes is one.
    edges = [
        ("harbour", "station", 8),
        ("station", "market", 9),
        ("market", "harbour", 3),
        ("market", "museum", 6),
        ("museum", "stadium", 4),
        ("stadium", "station", 2),
        ("stadium", "airport", 7),
    ]
    problem = MaxCutProblemModel(
        vertices=["harbour", "station", "market", "museum", "stadium", "airport"],
        edges=[{"source": a, "target": b, "weight": w} for a, b, w in edges],
        fixed_partition={"airport": 0},
    )
    assert max_cut.solve(problem, config=steps(3_000_000, seed)).cut_weight == 36


def test_solver_config_defaults():
    config = max_cut.SolverConfig()
    assert config.stop.time_limit_seconds == 30.0
    assert (config.stop.step_limit, config.stop.unimproved_step_limit) == (0, 0)
    assert (config.run.random_seed, config.run.parallel_solver_count, config.acceptance.late_acceptance_size) == (
        0,
        1,
        0,
    )
    assert (config.moves.change_weight, config.moves.swap_weight) == (0.8, 0.2)
    assert config.perturbation.enabled is True
    assert config.strategies.ruin_recreate_weight == 0.0
    assert config.strategies.descent_weight == 0.0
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
    config = max_cut.SolverConfig()
    with pytest.raises(ValueError):
        set_setting(config, attribute, value)


def test_unknown_config_knobs_are_refused():
    """SolverConfig carries the engine's knobs only."""
    config = max_cut.SolverConfig()
    for unknown in ("max_iterations", "stagnation_limit", "temperature", "cooling_rate"):
        assert not hasattr(config, unknown)
        with pytest.raises(AttributeError):
            setattr(config, unknown, 1)
    with pytest.raises(TypeError):
        max_cut.SolverConfig(max_iterations=0)


def test_solve_on_the_engine_object_and_on_the_model_agree():
    core = demo().to_core()
    assert max_cut.solve(core, config=steps(3000, seed=7)) is core
    problem = demo()
    model = max_cut.solve(problem, config=steps(3000, seed=7))
    assert isinstance(model, MaxCutProblemModel) and model is not problem
    assert problem.model_dump() == demo().model_dump()  # a model is not solved in place
    assert isinstance(core.score, max_cut.Score)
    assert (core.score.hard, core.score.soft) == (model.score_hard, model.score_soft)
    assert model.partition == dict(zip(model.vertices, core.assignment(), strict=True))
    assert model.cut_weight == core.cut_weight()


def test_the_web_demo_solves_to_a_feasible_partition():
    """The sample has min = max = 4: the exact-size swap-only path."""
    model = max_cut.solve(demo(), time_limit_seconds=1.0, random_seed=1)
    assert model.score_hard >= 0  # feasible
    sides = model.partition
    assert sum(sides.values()) == 4
    assert sides["A"] == 0
    assert sides["B"] == sides["E"]
    assert sides["C"] != sides["F"]
    assert model.score_soft == model.cut_weight


def test_a_step_limit_reproduces_the_same_solve():
    first = demo().to_core()
    second = demo().to_core()
    max_cut.solve(first, config=steps(2000, seed=11))
    max_cut.solve(second, config=steps(2000, seed=11))
    assert first.assignment() == second.assignment()
    assert (first.score.hard, first.score.soft) == (second.score.hard, second.score.soft)


def test_keyword_arguments_override_the_config():
    config = steps(100, seed=5)
    calls = []
    problem = demo()
    problem.min_partition_size = problem.max_partition_size = None  # flips allowed: something improves
    max_cut.solve(
        problem,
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
    config = max_cut.SolverConfig()
    before = config.stop.target_score
    max_cut.solve(demo(), time_limit_seconds=5.0, stop_at_first_feasible=True, config=config)
    assert config.stop.target_score == before  # the score limit went to a copy


def test_multi_start_returns_a_consistent_best():
    core = demo().to_core()
    max_cut.solve(core, time_limit_seconds=0.3, random_seed=1, parallel_solver_count=4)
    fresh = demo().to_core()
    fresh.set_assignment(core.assignment())
    rescored = max_cut.calculate_score(fresh)
    assert (core.score.hard, core.score.soft) == (rescored.hard, rescored.soft)


@pytest.mark.parametrize("parallel_solver_count", [1, 2])
def test_a_raising_on_new_best_raises_from_solve(parallel_solver_count):
    """The callback's exception reaches the caller, also from a parallel worker thread (no process abort)."""

    def fail(step, score):
        raise RuntimeError("on_new_best failed")

    problem = demo()
    problem.min_partition_size = problem.max_partition_size = None  # flips allowed: something improves
    with pytest.raises(RuntimeError, match="on_new_best failed"):
        max_cut.solve(problem, time_limit_seconds=5.0, parallel_solver_count=parallel_solver_count, on_new_best=fail)


def test_a_worker_thread_that_cannot_start_raises_instead_of_aborting():
    """Creating worker thread 1 fails (std::system_error, injected through the module's test
    seam): the worker already running is stopped and joined, and the error reaches the caller
    at once. A joinable std::thread destroyed on that path would call std::terminate."""
    import time

    from optimaru.max_cut import _core

    _core._fail_worker_thread_start(1)
    try:
        started = time.monotonic()
        with pytest.raises(RuntimeError, match="injected worker thread creation failure"):
            max_cut.solve(demo(), time_limit_seconds=30.0, parallel_solver_count=4)
        assert time.monotonic() - started < 10.0
    finally:
        _core._fail_worker_thread_start(-1)


def test_full_assert_solves_without_corruption():
    for exact in (True, False):
        config = steps(3000, seed=3)
        config.run.full_assert = True
        config.perturbation.unimproved_steps = 100
        config.strategies.ruin_recreate_weight = 0.05
        model = demo()
        if not exact:
            model.min_partition_size = model.max_partition_size = None
        core = model.to_core()
        max_cut.Solver(config).solve(core)
        plugin = model.to_core()
        max_cut.Solver(config).solve_with_constraints(plugin, get_constraints())
        assert core.score.is_feasible() and plugin.score.is_feasible()


def test_the_constraints_path_scores_with_the_picks():
    core = demo().to_core()
    max_cut.Solver(steps(2000)).solve_with_constraints(core, get_constraints())
    default = max_cut.calculate_score(core)
    assert (core.score.hard, core.score.soft) == (default.hard, default.soft)


def test_the_server_flow_round_trips_with_a_reweighted_selection():
    """engine._solve_metaheuristics: to_core -> solve(core, constraints=[replace(spec, ...)]) -> from_core."""
    core = demo().to_core()
    selection = replace_default(
        get_constraints(), "partition_size_bounds_cost", replace(partition_size_bounds_cost, weight=2.0)
    )
    result = max_cut.solve(
        core, time_limit_seconds=0.3, random_seed=42, parallel_solver_count=1, constraints=selection
    ).score
    back = MaxCutProblemModel.from_core(core)
    assert (back.score_hard, back.score_soft) == (result.hard, result.soft)
    assert back.cut_weight == core.cut_weight() and set(back.partition) == set(back.vertices)
    assert (result.hard, result.soft) == tuple(max_cut.calculate_score(core, selection))


def test_zero_budget_returns_the_start_partition():
    """No warm start: vertex i on side i % 2, a fixed vertex on its side (the default start)."""
    model = demo()
    model = max_cut.solve(model, time_limit_seconds=0)
    assert model.partition == {vertex: index % 2 for index, vertex in enumerate(model.vertices)}  # A fixed to 0
    assert model.cut_weight is not None and model.warm_start is False


def test_calculate_score_fills_the_model():
    model = demo()
    model.partition = {"A": 0, "B": 1, "C": 1, "D": 0, "E": 1, "F": 0, "G": 1, "H": 0}
    result = max_cut.calculate_score(model)
    assert (result.hard, result.soft) == (0, 63.0)
    assert (model.cut_weight, model.score_hard, model.score_soft) == (63, 0, 63.0)
    picked = max_cut.calculate_score(model, only(get_constraints(), "cut_weight_cost"))
    assert picked == (0, 63.0) and isinstance(picked, tuple)


def test_an_empty_problem_solves():
    core = max_cut.MaxCutProblem([])
    score = max_cut.solve(core, time_limit_seconds=1).score
    assert (score.hard, score.soft) == (0, 0.0)
    model = MaxCutProblemModel(vertices=[], edges=[])
    model = max_cut.solve(model, time_limit_seconds=1)
    assert (model.partition, model.cut_weight, model.score_hard, model.score_soft) == ({}, 0, 0, 0.0)


def test_inputs_of_the_wrong_type_are_refused():
    with pytest.raises(TypeError, match="MaxCutProblemModel or a MaxCutProblem"):
        max_cut.solve({"vertices": [], "edges": []})
    with pytest.raises(TypeError):
        max_cut.constraint_costs([])


def test_stop_at_first_feasible_has_no_soft_floor(monkeypatch):
    """stop_at_first_feasible hands the engine best_score_limit (0, -inf): only the hard level
    is compared, so no soft score, however low, misses the stop. A finite limit such as
    (0, -1e18) would never be reached by a soft score below -1e18. A soft score that low cannot
    be built here (its default soft terms are a reward (cut_weight_cost) and an opt-in term at
    weight 0), so the limit itself is checked; the stop is exercised end to end
    in the other packages' tests."""
    import optimaru.max_cut as package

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
