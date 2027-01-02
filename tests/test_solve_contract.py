"""The contract docs/solving.md states."""

import importlib
import inspect
import subprocess
import sys
import time
import typing

import pytest
from pydantic import BaseModel

import optimaru
from optimaru._models import SolveRequest
from optimaru._solve import solve_clock

from ._build import use_case_module
from ._problems import levels_of, score_of, small_problem
from ._settings import step_limited

SHARED_KEYWORDS = {
    "time_limit_seconds",
    "random_seed",
    "parallel_solver_count",
    "stop_at_first_feasible",
    "full_assert",
    "on_new_best",
    "config",
    "constraints",
}

# Their pydantic layer models a whole request: solve() returns a response model for a problem model.
REQUEST_MODEL_USE_CASES = [
    "employee_scheduling",
    "order_picking",
    "pickup_delivery",
    "school_timetabling",
    "vehicle_routing",
]


# The levels of each use case's compiled Score class, most important first. Two levels where a
# use case is not named: the engine's Score.
SCORE_LEVELS = {
    "bed_allocation": ["hard", "medium", "soft"],
    "food_packaging": ["hard", "medium", "soft"],
    "pickup_delivery": ["hard", "medium", "soft"],
    "project_job_scheduling": ["hard", "medium", "soft"],
    "task_assigning": ["hard", "soft0", "soft1", "soft2"],
    "vehicle_routing": ["hard", "medium", "soft"],
}


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_score_class_has_the_levels_of_the_use_case(use_case):
    score = use_case_module(use_case).Score
    levels = [name for name in ("hard", "medium", "soft", "soft0", "soft1", "soft2") if hasattr(score, name)]
    assert levels == SCORE_LEVELS.get(use_case, ["hard", "soft"])
    assert callable(score.is_feasible)


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_solve_takes_the_shared_keywords(use_case):
    module = use_case_module(use_case)
    assert "solve" in module.__all__
    parameters = inspect.signature(module.solve).parameters
    keyword_only = {name for name, parameter in parameters.items() if parameter.kind is parameter.KEYWORD_ONLY}
    assert SHARED_KEYWORDS <= keyword_only
    positional = [name for name, parameter in parameters.items() if parameter.kind is not parameter.KEYWORD_ONLY]
    assert len(positional) == 1  # the problem


@pytest.mark.parametrize("use_case", REQUEST_MODEL_USE_CASES)
def test_solve_points_a_request_model_at_solve_request(use_case):
    with pytest.raises(TypeError, match="solve_request"):
        use_case_module(use_case).solve(object())


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_solve_stops_at_the_first_feasible_solution_and_reports_it(use_case):
    """The target and the callback reach the engine: a 20 s solve of a small problem ends as
    soon as it is feasible, and on_new_best was called on the way, with steps that never go
    back and, last, the score the result carries. A use case with a score of its own hands
    both to the engine itself, and one that forgot would run out the 20 s."""
    module = use_case_module(use_case)
    reported = []
    started = time.monotonic()
    solved = module.solve(
        small_problem(use_case),
        time_limit_seconds=20.0,
        random_seed=1,
        stop_at_first_feasible=True,
        on_new_best=lambda step, score: reported.append((step, score)),
    )
    assert time.monotonic() - started < 10.0
    assert score_of(solved)[0] == 0
    steps = [step for step, _ in reported]
    assert steps and all(isinstance(step, int) for step in steps) and steps == sorted(steps)
    assert reported[-1][1].hard == 0
    assert levels_of(reported[-1][1]) == score_of(solved)


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_the_time_limit_counts_from_the_call(use_case):
    """The time limit counts from the call, not from the engine's start: inside a call that
    began a minute ago (an outer solve_clock, as a solve_request() that calls solve()), a
    30 s limit is spent before the problem is read, so the solve ends at once and returns a
    scored result. A use case whose config missed the call's start would search the 30 s,
    and one that keeps a deadline of its own from its own start would too."""
    module = use_case_module(use_case)
    problem = small_problem(use_case)
    with solve_clock(started=time.monotonic() - 60.0):
        started = time.monotonic()
        solved = module.solve(problem, time_limit_seconds=30.0, random_seed=1)
    assert time.monotonic() - started < 10.0
    assert len(score_of(solved)) >= 2


@pytest.mark.parametrize("portfolio", ["rotate", "best"])
@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_a_time_limit_of_zero_runs_the_construction_with_a_portfolio_too(use_case, portfolio):
    """Entry 0 of the portfolio is the plain construction, and without a time limit nothing stops it."""
    module = use_case_module(use_case)
    plain = module.solve(small_problem(use_case), time_limit_seconds=0, random_seed=1)
    config = module.SolverConfig()
    config.construction.portfolio = portfolio
    built = module.solve(small_problem(use_case), time_limit_seconds=0, random_seed=1, config=config)
    assert score_of(built) == score_of(plain)


LISTED_WEIGHT = 3


def _tripled(use_case):
    """Every default constraint at LISTED_WEIGHT times its weight. A start that was scored on the
    defaults instead would come out that much better and win."""
    weights = {row.name: row.default_weight for row in use_case_module(use_case).constraint_info()}
    picks = importlib.import_module(f"optimaru.{use_case}.constraints").get_constraints()
    return [type(pick)(weight=LISTED_WEIGHT * weights[pick.name]) for pick in picks]


# The engine has a solve for each: with a list, a start runs on a calculator of its own built from
# the picks.
SELECTIONS = {"no list": lambda use_case: None, "a list": _tripled}


@pytest.fixture(params=SELECTIONS)
def selection(request):
    """What a use case's solve() gets as `constraints`, as a function of the use case."""
    return SELECTIONS[request.param]


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_parallel_starts_return_the_best_single_start(use_case, selection):
    """Start i searches with random_seed + i and the best score wins, so three step-limited
    starts return what the best of the three single-start solves does. A solver that ran one
    start whatever the count says would return the first one's score. on_new_best reports
    start 0 alone: what a single-start solve reports.

    Ten steps tell the starts apart where 2,000 bring them all to one score. In a few use cases
    the problem is so small that neither does (bin packing, flight crew scheduling, project job
    scheduling, vehicle routing); there only the next two tests show that the other starts run.

    This needs a start limited by steps to be reproducible: a solver that splits its budget
    by the clock has to yield to a step limit, as conference scheduling's segments do. And it
    holds for one search: food packaging's starts meet between its searches, which it runs from a
    given plan only (tests/food_packaging/test_solve.py)."""
    module = use_case_module(use_case)
    picks = selection(use_case)

    def solve(seed, starts, steps):
        config = step_limited(module, steps)
        config.run.random_seed = seed
        config.run.parallel_solver_count = starts
        reported = []
        config.run.on_new_best = lambda step, score: reported.append((step, levels_of(score)))
        return score_of(module.solve(small_problem(use_case), config=config, constraints=picks)), reported

    for steps in (10, 2000):
        for seed in (0, 10, 20):
            singles = [solve(seed + start, 1, steps) for start in range(3)]
            assert solve(seed, 1, steps) == singles[0], "a step-limited start is not reproducible"
            best, reported = solve(seed, 3, steps)
            assert best == max(score for score, _ in singles)
            assert reported == singles[0][1]


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_every_start_reads_a_generator_of_picks(use_case):
    """A generator can be read only once, and every start builds its calculator from the picks."""
    module = use_case_module(use_case)

    def solve(picks):
        problem = small_problem(use_case)
        compiled = problem.to_core() if hasattr(problem, "to_core") else problem
        config = step_limited(module, 10)
        return score_of(module.solve(compiled, config=config, parallel_solver_count=3, constraints=picks))

    assert solve(pick for pick in _tripled(use_case)) == solve(_tripled(use_case))


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_a_failing_start_ends_a_multi_start_solve(use_case, selection):
    """The callback raises in start 0 of four: its exception reaches the caller, and the other
    starts stop at their next step instead of running out their 30 s."""

    def fail(_step, _score):
        raise ZeroDivisionError("in the callback")

    started = time.monotonic()
    with pytest.raises(ZeroDivisionError, match="in the callback"):
        use_case_module(use_case).solve(
            small_problem(use_case),
            time_limit_seconds=30.0,
            parallel_solver_count=4,
            on_new_best=fail,
            constraints=selection(use_case),
        )
    assert time.monotonic() - started < 10.0


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_every_start_runs_on_a_thread_of_its_own(use_case, selection):
    """The thread of start 1 fails to start (injected through the module's test seam): a solve
    with four starts stops start 0 and raises, and one with a single start needs no thread. A
    solver that ran one start whatever the count says would run out its time limit instead."""
    module = use_case_module(use_case)
    seam = importlib.import_module(f"optimaru.{use_case}._core")._fail_worker_thread_start

    def solve(starts, seconds):
        module.solve(
            small_problem(use_case),
            time_limit_seconds=seconds,
            parallel_solver_count=starts,
            constraints=selection(use_case),
        )

    seam(1)
    try:
        started = time.monotonic()
        with pytest.raises(RuntimeError, match="injected worker thread creation failure"):
            solve(4, 30.0)
        assert time.monotonic() - started < 10.0
        solve(1, 0.05)
    finally:
        seam(-1)


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_a_multi_start_solve_with_a_target_returns_the_score_of_its_solution(use_case, selection):
    """A start that reaches the target stops the others, and the best candidate wins, one that
    was stopped on the way included. Whichever start that is, the score on the result is the
    score of the solution on it: a stopped start hands over a scored candidate.

    This checks the scoring only. On problems this small every start is feasible within
    milliseconds, so the stop itself is what tests/engine/stop_test.cpp checks."""
    module = use_case_module(use_case)
    picks = selection(use_case)
    for seed in (0, 1, 2):
        started = time.monotonic()
        solved = module.solve(
            small_problem(use_case),
            time_limit_seconds=20.0,
            random_seed=seed,
            parallel_solver_count=4,
            stop_at_first_feasible=True,
            constraints=picks,
        )
        assert time.monotonic() - started < 10.0
        score = score_of(solved)  # read first: calculate_score() writes a compiled problem's score
        assert score[0] == 0
        compiled = solved.to_core() if hasattr(solved, "to_core") else solved
        unweighted = levels_of(module.calculate_score(compiled))
        times = 1 if picks is None else LISTED_WEIGHT
        assert score == pytest.approx([times * level for level in unweighted])


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_importing_a_use_case_imports_its_models(use_case):
    """pydantic is a dependency, so a package imports its models with itself and hands out the
    models functions as they are, not wrappers that import them on the first call."""
    module = use_case_module(use_case)
    loaded = subprocess.run(
        [sys.executable, "-c", f"import sys, optimaru.{use_case} as m; print(m.__name__ + '.models' in sys.modules)"],
        capture_output=True,
        text=True,
        check=True,
    ).stdout.strip()
    assert loaded == "True"
    if hasattr(module, "with_initial_solution"):
        assert module.with_initial_solution is module.models.with_initial_solution


# The request fields every use case's models.solve_request reads, named like solve()'s keywords.
REQUEST_FIELDS = {
    "name",
    "time_limit_seconds",
    "random_seed",
    "parallel_solver_count",
    "stop_at_first_feasible",
    "full_assert",
    "solver_parameters",
}


def _request_class(use_case):
    solve_request = use_case_module(use_case).models.solve_request
    first = next(iter(inspect.signature(solve_request).parameters))
    return typing.get_type_hints(solve_request)[first]


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_every_use_case_solves_a_pydantic_request_with_solve_request(use_case):
    """A compiled problem goes to solve(), a pydantic request to solve_request(): both in every
    use case, the package exporting both, and the request carrying the settings under the
    names of solve()'s keywords."""
    module = use_case_module(use_case)
    assert {"solve", "solve_request"} <= set(module.__all__)
    assert module.solve_request is module.models.solve_request
    request = _request_class(use_case)
    assert issubclass(request, SolveRequest)
    assert REQUEST_FIELDS <= request.model_fields.keys()
    shared = REQUEST_FIELDS - {"name", "solver_parameters"}
    assert shared <= SHARED_KEYWORDS
    parameters = inspect.signature(module.solve_request).parameters
    assert "constraints" in parameters and parameters["constraints"].kind is inspect.Parameter.KEYWORD_ONLY


def test_the_earlier_request_field_names_are_aliases():
    """timelimit and num_workers are read as time_limit_seconds and parallel_solver_count, in JSON,
    as keywords and as attributes; a model dumps the new names."""
    models = use_case_module("vehicle_routing").models
    RoutePlanRequest, RoutingInput = models.RoutePlanRequest, models.RoutingInput

    data = {
        "model_input": RoutingInput(depots=[], vehicles=[], visits=[]).model_dump(),
        "timelimit": 2,
        "num_workers": 3,
    }
    request = RoutePlanRequest.model_validate(data)
    assert (request.time_limit_seconds, request.parallel_solver_count) == (2, 3)
    assert (request.timelimit, request.num_workers) == (2, 3)
    assert RoutePlanRequest.model_validate_json(request.model_dump_json()) == request
    assert {"time_limit_seconds", "parallel_solver_count"} <= request.model_dump().keys()
    request.timelimit = 5
    assert request.time_limit_seconds == 5
    copied = request.model_copy(update={"timelimit": 7, "num_workers": 2})
    assert (copied.time_limit_seconds, copied.parallel_solver_count) == (7, 2)
    assert "timelimit" not in copied.model_dump() and request.time_limit_seconds == 5
    with pytest.raises(ValueError, match="same field"):
        request.model_copy(update={"timelimit": 7, "time_limit_seconds": 8})


def test_an_employee_scheduling_seed_in_settings_still_counts():
    """settings.random_seed and settings.stop_at_first_feasible are the request's fields under
    another name: the top-level one wins once it is given."""
    ScheduleRequest = use_case_module("employee_scheduling").models.ScheduleRequest

    model_input = small_request_input("employee_scheduling")
    request = ScheduleRequest(model_input=model_input, settings={"random_seed": 7})
    assert request.random_seed == 7 and request._effective("random_seed") == 7
    request.settings.random_seed = 9
    assert request._effective("random_seed") == 9
    reloaded = ScheduleRequest.model_validate_json(request.model_dump_json())
    assert (reloaded.random_seed, reloaded.settings.random_seed, reloaded._effective("random_seed")) == (9, 9, 9)
    request.random_seed = 3
    assert request._effective("random_seed") == 3
    assert ScheduleRequest.model_validate(request.model_dump())._effective("random_seed") == 3
    with pytest.raises(ValueError):  # a new name and its earlier name together are refused
        ScheduleRequest(model_input=model_input, timelimit=1, time_limit_seconds=2)
    with pytest.raises(ValueError):
        data = model_input.model_dump()
        type(model_input).model_validate({**data, "rules": data["constraints"]})


def small_request_input(use_case):
    from optimaru.employee_scheduling.demo import generate_demo_data

    return generate_demo_data(workers=6, days=4).model_input


MODEL_USE_CASES = sorted(set(optimaru.__all__) - set(REQUEST_MODEL_USE_CASES))


@pytest.mark.parametrize("use_case", MODEL_USE_CASES)
def test_solve_request_is_solve_with_the_request_settings(use_case):
    """Where the request wraps the problem model, solve_request(request) is solve(model, ...) with
    the request's settings as the keywords: the same step-limited result, the request unchanged."""
    module = use_case_module(use_case)
    problem = small_problem(use_case)
    model = problem if isinstance(problem, BaseModel) else _model_of(module, problem)
    request = _request_class(use_case)(
        model_input=model, time_limit_seconds=60.0, random_seed=3, solver_parameters={"stop": {"step_limit": 500}}
    )
    before = request.model_dump()
    solved = module.solve_request(request)
    direct = module.solve(model, random_seed=3, config=step_limited(module, 500))
    assert type(solved) is type(direct)
    assert score_of(solved) == score_of(direct)
    assert request.model_dump() == before


def _model_of(module, problem):
    model_class = _request_class(module.__name__.rsplit(".", 1)[1]).model_fields["model_input"].annotation
    return model_class.from_core(problem)


@pytest.mark.parametrize("use_case", optimaru.__all__)
def test_every_move_keeps_the_score_right(use_case):
    """All moves of `move/custom/` on, those that are off by default too, with every score checked."""
    module = use_case_module(use_case)
    config = step_limited(module, 2_000)
    for name in dir(config.custom_moves):
        if isinstance(getattr(config.custom_moves, name), bool):
            setattr(config.custom_moves, name, True)
    config.run.random_seed = 1
    config.run.full_assert = True
    module.solve(small_problem(use_case), config=config)
