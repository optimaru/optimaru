"""solve() on the compiled table, and solve_request() in both modes with its weights."""

import time

import pytest

import optimaru.school_timetabling as st
from optimaru.school_timetabling.models import SolveConfig, TimetableProblemModel

from .conftest import solve_dict


def test_demo_problem_solves_feasible(problem):
    result = solve_dict(
        problem,
        time_limit_seconds=20.0,
        random_seed=42,
        stop_at_first_feasible=True,
    )

    assert result["status"] == "FEASIBLE"
    assert result["wall_time_seconds"] > 0.0
    assert result["best_objective_bound"] is None
    assert len(result["lessons"]) == 40
    # Canonical mode has full parity, so there are no 'unsupported' notes.
    assert result["notes"] == []

    # class_conflict_cost / teacher_conflict_cost: a class / a teacher (team-teaching co-teachers
    # included) has one lesson at a time.
    class_slots = set()
    teacher_slots = set()
    for lesson in result["lessons"]:
        slot = (lesson["slot"]["day"], lesson["slot"]["period"])
        assert (lesson["class_group_id"], slot) not in class_slots
        class_slots.add((lesson["class_group_id"], slot))
        for teacher_id in lesson["teacher_ids"]:
            assert (teacher_id, slot) not in teacher_slots
            teacher_slots.add((teacher_id, slot))

    # disallowed_slot_cost: Kim (T_KOR) is unavailable Monday period 1.
    for lesson in result["lessons"]:
        if "T_KOR" in lesson["teacher_ids"]:
            assert (lesson["slot"]["day"], lesson["slot"]["period"]) != (0, 1)

    # unassigned_lessons_cost: the periods of every course are kept.
    per_course: dict[str, int] = {}
    for lesson in result["lessons"]:
        per_course[lesson["course_id"]] = per_course.get(lesson["course_id"], 0) + 1
    for course in problem["courses"]:
        assert per_course[course["id"]] == course["periods_per_week"]

    # room_capacity_cost: every special-room lesson gets a room (on hard 0 the greedy pass always succeeds).
    for lesson in result["lessons"]:
        if lesson["subject_id"] == "SCI":
            assert lesson["room_id"] == "R_SCI"
        elif lesson["subject_id"] == "PE":
            assert lesson["room_id"] == "R_GYM"
        else:
            assert lesson["room_id"] is None

    # penalties are the raw soft counts keyed by the soft constraint names, objective_value the
    # sum weighted by the defaults.
    assert set(result["penalties"]) == {
        "teacher_gap_cost",
        "teacher_workday_cost",
        "teacher_free_day_cost",
        "class_gap_cost",
        "avoided_period_cost",
        "non_preferred_period_cost",
    }
    default_weights = {
        "teacher_gap_cost": 20,
        "teacher_workday_cost": 3,
        "teacher_free_day_cost": 30,
        "class_gap_cost": 10,
        "avoided_period_cost": 5,
        "non_preferred_period_cost": 1,
    }
    assert result["objective_value"] == sum(
        default_weights[name] * count for name, count in result["penalties"].items()
    )


def test_solve_quickstart_mode(problem):
    result = solve_dict(
        problem,
        mode="quickstart",
        time_limit_seconds=10.0,
        random_seed=42,
        stop_at_first_feasible=True,
    )
    assert result["status"] in ("FEASIBLE", "INFEASIBLE")
    assert len(result["lessons"]) == 40
    # The limits of the approximate quickstart conversion are left in notes (penalties are empty).
    assert any("soft" in note for note in result["notes"])
    assert result["penalties"] == {}


def test_solve_takes_the_compiled_table_and_returns_it(problem):
    converted = st.convert_problem(problem)
    solved = st.solve(converted.table, time_limit_seconds=10.0, random_seed=1, stop_at_first_feasible=True)
    assert solved is converted.table
    assert solved.score.hard == 0
    assert (solved.score.hard, solved.score.soft) == (
        st.calculate_score(solved).hard,
        st.calculate_score(solved).soft,
    )
    with pytest.raises(TypeError, match=r"pass converted\.table"):
        st.solve(converted)
    with pytest.raises(TypeError, match="solve_request"):
        st.solve(problem)


def test_solve_accepts_config_objects(problem):
    # models.SolveConfig gives the SolverConfig, and so the quickstart one.
    model_cfg = SolveConfig(acceptance={"late_acceptance_size": 100})
    converted = st.convert_problem(problem)
    st.solve(
        converted.table, time_limit_seconds=10.0, random_seed=1, stop_at_first_feasible=True, config=model_cfg.to_core()
    )
    assert len(st.convert_solution(converted)["lessons"]) == 40
    quick = st.quickstart.convert_problem(problem)
    st.quickstart.solve(quick.table, time_limit_seconds=5.0, random_seed=1, config=model_cfg.to_quickstart())
    assert len(st.quickstart.convert_solution(quick)["lessons"]) == 40

    # The config is copied: the keywords do not leak into it.
    cfg = st.SolverConfig()
    cfg.acceptance.late_acceptance_size = 100
    st.solve(st.convert_problem(problem).table, time_limit_seconds=0.2, random_seed=5, config=cfg)
    assert (cfg.acceptance.late_acceptance_size, cfg.run.random_seed) == (100, 0)

    # A config of the other domain does not fit.
    with pytest.raises(TypeError):
        st.solve(st.convert_problem(problem).table, config=st.quickstart.SolverConfig())
    with pytest.raises(TypeError):
        st.quickstart.solve(quick.table, config=st.SolverConfig())
    with pytest.raises(ValueError, match="no constraint selection"):
        st.quickstart.solve(quick.table, constraints=st.get_constraints())


def test_solve_weights_override(problem):
    weights = {"teacher_gap_cost": 0, "teacher_workday_cost": 1, "class_gap_cost": 2}
    result = solve_dict(
        problem,
        time_limit_seconds=5.0,
        random_seed=3,
        stop_at_first_feasible=True,
        weights=weights,
    )
    # Keys not given keep the component defaults.
    effective = {
        "teacher_gap_cost": 0,
        "teacher_workday_cost": 1,
        "teacher_free_day_cost": 30,
        "class_gap_cost": 2,
        "avoided_period_cost": 5,
        "non_preferred_period_cost": 1,
    }
    assert result["objective_value"] == sum(effective[name] * count for name, count in result["penalties"].items())

    with pytest.raises(ValueError, match="canonical"):
        solve_dict(problem, mode="quickstart", weights=weights)
    with pytest.raises(ValueError, match="mode"):
        solve_dict(problem, mode="cpsat")


def test_solve_weights_take_non_integer_values(problem):
    """`config.cost.weights` are plain numbers, like a pick's weight."""
    result = solve_dict(
        problem, time_limit_seconds=2.0, random_seed=3, stop_at_first_feasible=True, weights={"teacher_gap_cost": 2.5}
    )
    defaults = dict(st.constraints.default_weights(), teacher_gap_cost=2.5)
    assert result["objective_value"] == pytest.approx(
        sum(defaults[name] * count for name, count in result["penalties"].items())
    )


@pytest.mark.parametrize("old", ["teacher_gap", "class_gap", "non_preferred_period"])
def test_solve_weights_refuse_the_old_keys(problem, old):
    with pytest.raises(ValueError, match="unknown soft weight"):
        solve_dict(problem, time_limit_seconds=0.1, weights={old: 1})


def test_weights_and_constraints_do_not_mix(problem):
    """A selection carries its own weights: `config.cost.weights` next to it would be ignored, so they raise."""
    with pytest.raises(ValueError, match="without constraints="):
        solve_dict(problem, time_limit_seconds=0.1, weights={"teacher_gap_cost": 1}, constraints=st.get_constraints())
    cfg = st.SolverConfig()
    cfg.cost.weights = st.ObjectiveWeights(teacher_gap_cost=1)
    with pytest.raises(ValueError, match="without constraints="):
        st.solve(
            st.convert_problem(problem).table, time_limit_seconds=0.1, config=cfg, constraints=st.get_constraints()
        )
    with pytest.raises(ValueError, match="without constraints="):  # the problem model: the request's weights
        st.solve(
            TimetableProblemModel.model_validate(problem),
            time_limit_seconds=0.1,
            config=cfg,
            constraints=st.get_constraints(),
        )


def test_solve_of_the_model_gives_changed_config_weights_to_the_requests_weights(problem, monkeypatch):
    """`config.cost.weights` is a compiled object, which the JSON of a request cannot carry among its
    solver parameters: the request `solve(model, config=...)` describes holds the weights that differ."""
    described = []
    monkeypatch.setattr(st, "solve_request", lambda request, constraints=None: described.append(request))
    model = TimetableProblemModel.model_validate(problem)
    cfg = st.SolverConfig()
    st.solve(model, config=cfg)
    cfg.cost.weights = st.ObjectiveWeights(teacher_gap_cost=2.5, class_gap_cost=0)
    st.solve(model, config=cfg)
    cfg.stop.step_limit = 50
    st.solve(model, config=cfg)

    changed = {"teacher_gap_cost": 2.5, "class_gap_cost": 0.0}
    assert [(request.weights, request.solver_parameters) for request in described] == [
        (None, {}),
        (changed, {}),
        (changed, {"stop": {"step_limit": 50}}),
    ]
    sent = described[-1].model_dump(mode="json")  # all of it is JSON now: the request reads back as itself
    assert st.models.TimetableRequest.model_validate(sent).model_dump(mode="json") == sent


def test_default_weights_go_with_constraints(problem):
    """weights= equal to the defaults changes nothing, so it is accepted next to a selection like config.cost.weights."""
    defaults = st.constraints.default_weights()  # the six soft names, as the server sends them
    for weights in (defaults, {"teacher_gap_cost": defaults["teacher_gap_cost"]}):
        result = solve_dict(
            problem, time_limit_seconds=0.5, random_seed=3, weights=weights, constraints=st.get_constraints()
        )
        assert result["lessons"]


@pytest.mark.parametrize("bad", [-20, float("nan"), float("inf")])
def test_solve_weights_refuse_non_finite_and_negative_values(problem, bad):
    with pytest.raises(ValueError, match="teacher_gap_cost: weight must be finite and >= 0"):
        solve_dict(problem, time_limit_seconds=0.1, weights={"teacher_gap_cost": bad})


def test_config_weights_refuse_bools():
    with pytest.raises(TypeError, match="teacher_gap_cost: weight must be a number, not True"):
        st.ObjectiveWeights(teacher_gap_cost=True)


def _boom(_step, _score):
    raise RuntimeError("boom")


def _solve_table(problem: dict, mode: str, **keywords) -> None:
    """The compiled solve of either domain on `problem`."""
    domain = st if mode == "canonical" else st.quickstart
    domain.solve(domain.convert_problem(problem).table, **keywords)


@pytest.mark.parametrize("mode", ["canonical", "quickstart"])
def test_a_raising_on_new_best_raises_from_a_multi_start_solve(problem, mode):
    """Four parallel starts (canonical: its own solve on optimaru::solve_parallel_starts;
    quickstart: the engine's multi-start) and a 30 s budget: the callback's exception reaches
    Python instead of aborting the process, and the other starts stop at once instead of
    using up the budget."""
    started = time.monotonic()
    with pytest.raises(RuntimeError, match="boom"):
        _solve_table(problem, mode, time_limit_seconds=30.0, parallel_solver_count=4, on_new_best=_boom)
    assert time.monotonic() - started < 10.0


@pytest.mark.parametrize("mode", ["canonical", "quickstart"])
def test_a_worker_thread_that_cannot_start_raises_instead_of_aborting(problem, mode):
    """Creating worker thread 1 fails (std::system_error, injected through the module's test
    seam): the worker already running is stopped and joined, and the error reaches the caller
    at once. A joinable std::thread destroyed on that path would call std::terminate."""
    from optimaru.school_timetabling import _core

    _core._fail_worker_thread_start(1)
    try:
        started = time.monotonic()
        with pytest.raises(RuntimeError, match="injected worker thread creation failure"):
            _solve_table(problem, mode, time_limit_seconds=30.0, parallel_solver_count=4)
        assert time.monotonic() - started < 10.0
    finally:
        _core._fail_worker_thread_start(-1)


def test_stop_at_first_feasible_stops_whatever_the_soft_total(problem):
    """stop_at_first_feasible compares the hard level only (best_score_limit (0, -inf)).

    Every enabled soft penalty at weight 1e21 puts the soft score far below -1e18 at the
    first feasible solution: the solve still stops there instead of running its whole
    30 s. A limit of (0, -1e18) would never be reached by such a score.
    """
    import dataclasses
    import time

    import optimaru.school_timetabling as package
    from optimaru.school_timetabling.constraints import get_constraints

    info = {row.name: row for row in package.constraint_info()}

    def heavy(spec):
        row = info[spec.name]
        soft_penalty = row.default_level == "soft" and row.default_enabled and not row.reward
        return dataclasses.replace(spec, weight=1e21) if soft_penalty else spec

    seen = []
    started = time.monotonic()
    package.solve(
        package.convert_problem(problem).table,
        time_limit_seconds=30.0,
        random_seed=1,
        stop_at_first_feasible=True,
        on_new_best=lambda _step, score: seen.append(score),
        constraints=[heavy(spec) for spec in get_constraints()],
    )
    assert time.monotonic() - started < 20.0
    assert seen[-1].hard == 0 and seen[-1].soft < -1e18


def test_a_constraint_given_by_name_is_refused_with_the_way_to_build_it(problem):
    table = st.convert_problem(problem).table
    with pytest.raises(TypeError, match="spec_named"):
        st.solve(table, constraints=["teacher_gap_cost"])
    request = st.models.TimetableRequest(model_input=problem)
    with pytest.raises(TypeError, match="spec_named"):
        st.solve_request(request, constraints=["teacher_gap_cost"])


def test_kempe_chain_moves_keep_the_score_exact(problem):
    """KempeChainMove trades a chain of lessons between two slots. On by default; under
    full_assert (the score re-checked after every move and undo), and the fixed lesson stays."""
    assert st.SolverConfig().custom_moves.kempe_chain is True
    converted = st.convert_problem(problem)
    config = st.SolverConfig()
    config.run.full_assert = True
    config.run.random_seed = 3
    config.stop.step_limit = 3_000
    config.stop.time_limit_seconds = 600.0
    fixed = [(lesson.pinned, lesson.slot) for lesson in converted.table.lessons if lesson.pinned]
    for _ in range(2):
        st.solve(converted.table, config=config)
    assert fixed
    assert [(lesson.pinned, lesson.slot) for lesson in converted.table.lessons if lesson.pinned] == fixed
    recomputed = st.calculate_score(converted.table)
    assert (converted.table.score.hard, converted.table.score.soft) == (recomputed.hard, recomputed.soft)
