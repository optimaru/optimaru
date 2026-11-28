"""School timetabling — Python wrapper of the C++ solver on the optimaru engine.

The default entry point is the canonical full-parity pipeline:
`convert_problem` moves API_SPEC.md's `TimetableProblem` JSON into the
canonical C++ domain (`_core.canon`, every hard and soft constraint of the
CP-SAT reference), local search solves it, and `convert_solution` turns the
result back into a canonical `Timetable` JSON. `solve` bundles all of it::

    import optimaru.school_timetabling as st

    result = st.solve(problem_dict, time_limit_seconds=10.0, random_seed=42)
    print(result["status"], result["penalties"], result["notes"])

The quickstart domain (7 teacher/class/room terms, slotRoom composite
encoding) remains available through `mode="quickstart"` and
`optimaru.school_timetabling.quickstart` (an approximate conversion; its limits are in the
quickstart module docstring). The top-level classes `Timeslot`/`Room`/`Lesson`/
`Timetable`/`Solver`/`SolverConfig` belong to the quickstart domain; the
canonical domain classes live in the `canon` submodule (`canon.Lesson`,
`canon.Timetable`, `canon.Solver`, `canon.SolverConfig`,
`canon.ObjectiveWeights`, ...). The constraint catalog is the canonical one:
`list_constraints()`, `constraint_info()` (default level / weight per
constraint, read off the C++ components) and `constraint_costs(table)` (the raw
per-constraint costs of a `canon.Timetable`).

The cost function defaults to the monolithic incremental calculator (fast
path); `constraints=` selects a plugin assembly instead (see `constraints.py`)::

    from optimaru.school_timetabling.constraints import Assembly

    result = st.solve(
        problem,
        constraints=Assembly().add("teacher_gap_cost", weight=40).drop("teacher_workday_cost"),
    )

A pydantic request (`models.TimetableRequest`: the problem as `models.TimetableProblemModel`
with the settings of one solve) goes to `solve_request`, which returns a
`models.TimetableResultModel`. The pydantic mirrors of the engine classes (for
serialization) live in `optimaru.school_timetabling.models` too.
"""

import time

from .. import _api
from .._config import grouped as _grouped
from .._constraint import require_costs
from .._solve import FIRST_FEASIBLE_LIMIT, solver_config
from . import quickstart
from ._core import (
    ConstraintInfo,
    Lesson,
    Room,
    Score,
    Solver,
    SolverConfig,
    Timeslot,
    Timetable,
    calculate_score,
    canon,
    constraint_info,
)
from .constraints import (
    UNASSIGNED_LESSONS_SOFT_WEIGHT,
    Assembly,
    AvoidedPeriodCost,
    BlockAdjacencyCost,
    ClassConflictCost,
    ClassGapCost,
    Constraint,
    CourseMaxPeriodsPerDayCost,
    DisallowedSlotCost,
    FixedSlotsCost,
    NonPreferredPeriodCost,
    ParallelGroupsCost,
    RoomCapacityCost,
    TeacherConflictCost,
    TeacherFreeDayCost,
    TeacherGapCost,
    TeacherMaxConsecutivePeriodsCost,
    TeacherMaxPeriodsCost,
    TeacherWorkdayCost,
    UnassignedLessonsCost,
    get_constraints,
    list_constraints,
    spec_named,
)
from .convert import (
    _DEFAULTS,
    _SOFT_DEFAULTS,
    ConvertedProblem,
    OccupancyGroup,
    _fast_path_weights,
    _soft_weights,
    convert_problem,
    convert_solution,
    inject_solution,
)
from .models import parameter_uses, solve_request

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)
canon.SolverConfig = _grouped(canon.SolverConfig, module=__name__ + ".canon")

#: The raw per-constraint costs of a `canon.Timetable` (the canonical domain):
#: ``{name: {costs, weight, exponent, hard, global, level, reward,
#: level_flippable, name, label}}``, in list_constraints() order.
constraint_costs = canon.constraint_costs

__all__ = [
    "UNASSIGNED_LESSONS_SOFT_WEIGHT",
    "Assembly",
    "AvoidedPeriodCost",
    "BlockAdjacencyCost",
    "ClassConflictCost",
    "ClassGapCost",
    "Constraint",
    "ConstraintInfo",
    "ConvertedProblem",
    "CourseMaxPeriodsPerDayCost",
    "DisallowedSlotCost",
    "FixedSlotsCost",
    "Lesson",
    "NonPreferredPeriodCost",
    "OccupancyGroup",
    "ParallelGroupsCost",
    "Room",
    "RoomCapacityCost",
    "Score",
    "Solver",
    "SolverConfig",
    "TeacherConflictCost",
    "TeacherFreeDayCost",
    "TeacherGapCost",
    "TeacherMaxConsecutivePeriodsCost",
    "TeacherMaxPeriodsCost",
    "TeacherWorkdayCost",
    "Timeslot",
    "Timetable",
    "UnassignedLessonsCost",
    "calculate_score",
    "canon",
    "constraint_costs",
    "constraint_info",
    "convert_problem",
    "convert_solution",
    "get_constraints",
    "inject_solution",
    "list_constraints",
    "quickstart",
    "solve",
    "solve_request",
]


def _read_once(constraints):
    """``constraints`` as a list unless it is None or an `Assembly`: the picks are read more than
    once (the parameter check, then the solve or the request), which a generator would not survive."""
    if constraints is None or isinstance(constraints, Assembly):
        return constraints
    return list(constraints)


def _picks_of(constraints) -> list[Constraint]:
    """`solve(constraints=...)`'s argument as a list of specs.

    An `Assembly` is taken as it is (its add() replaces a name it already
    holds); any other iterable of specs and/or names goes through
    `get_constraints`, so an empty list is a ValueError and a constraint
    named several times is one instance per pick — the same contract as the
    C++ `applyConstraints`."""
    if isinstance(constraints, Assembly):
        return list(constraints)
    return get_constraints([spec_named(item) if isinstance(item, str) else item for item in constraints])


def _assemble_plugin(constraints):
    """Assembly of the plugin path: (DecomposedCalculator, soft weights for
    rescoring keyed by constraint name, unassigned-penalty weight).

    Each pick's ``weight=None`` is its component's default weight (the C++
    kDefaultWeight, `constraint_info()`), the same as on the fast path. The
    rescoring weights (objective_value) mirror the assembly: a picked soft
    constraint takes its effective weight, a soft constraint left out of the
    selection 0. A soft constraint picked several times takes the sum of its
    instances' effective weights, which is exactly their linear contribution
    (``w1 * c + w2 * c``). objective_value stays that linear weighted sum of the
    raw penalties: like a pick's exponent, an offset / clip shapes the search
    score only; `constraints.score(canon.constraint_costs(table, picks), picks)`
    is the exact score of the selection. They are plain numbers — no integer
    requirement, and no `ObjectiveWeights` field needed: a soft constraint that
    is not on the default path yet is weighed like any other.

    The third value is a float only for an assembly that demotes every
    instance of `unassigned_lessons_cost` to soft (the sum of their effective
    weights) or leaves it out altogether (0.0), and None while one instance
    stays hard — it tells `convert_solution` whether unassigned lessons may
    remain in the result and what each one costs.
    """
    picks = _picks_of(constraints)
    calculator = canon.DecomposedCalculator(picks)  # the C++ knob checks
    report = dict.fromkeys(_SOFT_DEFAULTS, 0.0)  # soft terms missing from the selection are 0
    unassigned_weight: float | None = 0.0  # without the constraint, unassigned lessons are free
    for spec in picks:
        weight = _DEFAULTS[spec.name] if spec.weight is None else float(spec.weight)
        if spec.name in report:
            report[spec.name] += weight  # a repeated soft pick: the instances add up
        if spec.name == UnassignedLessonsCost.name:
            # Hard means unassigned lessons cannot occur (the engine does not enable the moves
            # either); one hard instance is enough.
            if spec.level != "soft":
                unassigned_weight = None
            elif unassigned_weight is not None:
                unassigned_weight += weight
    return calculator, report, unassigned_weight


def _resolve_config(config, *, canonical: bool):
    """The config argument as the core SolverConfig of the mode (None stays None: the engine defaults)."""
    if config is None:
        return None
    if canonical:
        if isinstance(config, canon.SolverConfig):
            return config
        if hasattr(config, "to_canon"):
            return config.to_canon()
        raise ValueError("a canonical-mode config must be a canon.SolverConfig or an object with to_canon()")
    if isinstance(config, SolverConfig):
        return config
    if hasattr(config, "to_core"):
        return config.to_core()
    raise ValueError("a quickstart-mode config must be a SolverConfig or an object with to_core()")


def _check_mode(mode: str, weights, constraints) -> bool:
    """Whether `mode` is canonical. Refuses an unknown mode, and weights or constraints in quickstart mode."""
    if mode not in ("canonical", "quickstart"):
        raise ValueError(f"unknown mode: {mode!r} (canonical | quickstart)")
    canonical = mode == "canonical"
    if weights is not None and not canonical:
        raise ValueError("weights are supported in canonical mode only")
    if constraints is not None and not canonical:
        raise ValueError("constraints are supported in canonical mode only")
    return canonical


def _check_selection_weights(constraints, weights) -> None:
    """Refuses weights other than the defaults next to a selection: a selection carries its own weights.

    `weights` is a ``weights=`` dict or a `canon.ObjectiveWeights`, or None.
    """
    if constraints is None or weights is None:
        return
    if isinstance(weights, dict):
        weights = _fast_path_weights(weights)
    if _soft_weights(weights) != _soft_weights():
        raise ValueError(
            "weights / config.cost.weights apply to the default fast path only; with constraints=, give each pick its weight"
        )


def _check_initial(initial) -> None:
    """Refuses an ``initial_solution`` that is not a dict with ``lessons``."""
    if initial is not None and not (isinstance(initial, dict) and "lessons" in initial):
        raise ValueError("initial_solution has no lessons")


#: The keywords of ``solve()`` that are fields of the same name in a `models.TimetableRequest`.
_REQUEST_KEYWORDS = (
    "time_limit_seconds",
    "random_seed",
    "parallel_solver_count",
    "stop_at_first_feasible",
    "full_assert",
)


def _api_request(problem: dict, keywords: dict):
    """A ``solve()`` call as the `models.TimetableRequest` and the selection that ``solve_request`` takes.

    For the optimaru API, which solves this use case with ``solve_request``. ``config``
    travels as the fields that differ from the mode's defaults: its time limit, seed,
    parallel starts, ``full_assert``, first-feasible limit and weights as the request's
    fields of those names (a keyword still wins over them, as it does here), the rest as
    ``solver_parameters``.
    """
    from .models import TimetableProblemModel, TimetableRequest

    mode, weights, constraints = keywords["mode"], keywords["weights"], keywords["constraints"]
    constraints = _read_once(constraints)
    canonical = _check_mode(mode, weights, constraints)
    fields = {name: keywords[name] for name in _REQUEST_KEYWORDS}
    parameters: dict = {}
    config = _resolve_config(keywords["config"], canonical=canonical)
    if config is not None:
        if config.run.on_new_best is not None:
            raise ValueError("on_new_best is a callback, which cannot be sent to the optimaru API")
        defaults = type(config)().to_dict()
        # Every setting, by group, that differs from the default travels in solver_parameters by
        # group, except those the request has fields for; `weights` (an ObjectiveWeights) is
        # the one object, read by its weights. tests/test_api.py checks that a default config sends nothing.
        as_fields = {
            ("stop", "time_limit_seconds"): "time_limit_seconds",
            ("run", "random_seed"): "random_seed",
            ("run", "parallel_solver_count"): "parallel_solver_count",
        }
        if canonical:
            value = config.cost.weights
            # An ObjectiveWeights compares by identity: by its weights, then.
            if weights is None and _soft_weights(value) != _soft_weights():
                weights = _soft_weights(value)
        for group, settings in config.to_dict().items():
            for name, value in settings.items():
                if group == "cost" or value == defaults[group][name]:
                    continue
                if (group, name) in as_fields:
                    if fields[as_fields[(group, name)]] is None:
                        fields[as_fields[(group, name)]] = value
                elif (group, name) == ("run", "full_assert"):
                    fields["full_assert"] = fields["full_assert"] or value
                elif (group, name) == ("stop", "target_score") and tuple(value) == tuple(FIRST_FEASIBLE_LIMIT):
                    fields["stop_at_first_feasible"] = True  # -inf has no JSON: it travels as the flag
                else:
                    parameters.setdefault(group, {})[name] = _api._plain(value, f"config.{group}.{name}")
    # What a local solve refuses before it starts, refused before anything is sent.
    _check_selection_weights(constraints, weights)
    if canonical and constraints is not None:
        require_costs(parameter_uses(problem), _picks_of(constraints))
    initial = keywords["initial_solution"]
    _check_initial(initial)
    request = TimetableRequest(
        model_input=TimetableProblemModel.model_validate(problem),
        mode=mode,
        weights=weights,
        solver_parameters=parameters,
        initial_solution=initial,
        **{name: value for name, value in fields.items() if value is not None},
    )
    return request, constraints


@_api.solve_by_request(_api_request)
def solve(
    problem: dict,
    *,
    mode: str = "canonical",
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    weights: dict | None = None,
    constraints=None,
    on_new_best=None,
    config=None,
    initial_solution: dict | None = None,
) -> dict:
    """High-level API: solves a canonical `TimetableProblem` dict and returns a
    canonical `Timetable` dict.

    ``mode="canonical"`` (default) honours every hard and soft constraint of
    the CP-SAT reference through the st::canon domain.
    ``mode="quickstart"`` is the approximate quickstart-domain conversion
    (unsupported constraints are reported in notes).

    ``initial_solution`` is where the search starts: a `Timetable` dict, as a
    solve returned it. Problems here are dicts, so this keyword takes the place
    of the `with_initial_solution` function of the other use cases, under the
    same contract. Lessons are matched by course id, and neither dict is
    changed. Periods the solution leaves out are placed by construction, and a
    solution holding every period is the exact starting point. `fixed_slots`
    are problem facts: they are kept, and a course's other slots must fit its
    free periods, so a complete solution that moves a fixed lesson is rejected. room_id is
    ignored, as it is recomputed from the result. Raises ValueError on an
    unknown course, a slot outside the calendar, a course given twice at one
    time, more slots than a course has free periods, or parallel sections at
    different times (see `inject_solution`). A time a course may not use is
    accepted and scores as a hard violation, so an INFEASIBLE result can be
    resumed.

    ``config`` becomes the base configuration: pass the mode's `_core`
    SolverConfig as is, or an object with `to_canon()`/`to_core()`
    (`models.SolveConfig`). None means the engine defaults (30 s budget).
    Explicit keyword arguments override config.

    ``weights`` is a dict of soft weights for the default fast path, keyed by
    the soft constraint names (a subset of teacher_gap_cost /
    teacher_workday_cost / teacher_free_day_cost / class_gap_cost /
    avoided_period_cost / non_preferred_period_cost; omitted keys keep the
    component defaults 20/3/30/10/5/1; a soft constraint without a
    `canon.ObjectiveWeights` field is not scored on this path, so a weight for
    it other than its default raises ValueError). It becomes ``config.cost.weights``
    (`canon.ObjectiveWeights`, which rejects a bool, a non-finite or a negative
    weight). Canonical mode only. Next to ``constraints`` it must equal the
    defaults, like ``config.cost.weights`` — a selection carries its own weights.

    ``constraints`` is a plugin constraint selection (canonical mode only; see
    the `constraints` module): an `Assembly`, or an iterable of specs and/or
    names (an empty list raises ValueError; a constraint named several times
    is one instance per pick, each with its own knobs).
    ``None`` (default) keeps the monolithic incremental calculator's fast path.
    When given, the search runs on the assembled `canon.DecomposedCalculator`:
    a pick's ``weight=None`` is the component default (never ``weights`` /
    ``config.cost.weights``, which must then stay at the defaults), and the search
    is single-start (parallel_solver_count ignored). The response's penalties
    are always the canonical rescore (raw soft counts, independent of the
    selection), and objective_value uses the selection's effective soft
    weights (a picked soft constraint its weight, the sum of them for one
    picked several times, one left out 0; exponent / offset / clip shape the
    search score only). status also
    follows the canonical hard rescore (e.g. a selection that demotes a hard
    constraint to soft and then violates it is INFEASIBLE).

    Only a selection that demotes `unassigned_lessons_cost` to soft accepts
    unassigned lessons as a **result** (partial timetabling, the CP-SAT
    reference's relaxed weekly-period counts): the search gains unassign
    moves, the unfilled periods are reported as
    `penalties["unassigned_lessons_cost"]` instead of a hard violation, and
    status comes from the hard rescore without that term. One unassigned
    period costs that component's weight — give it
    `UNASSIGNED_LESSONS_SOFT_WEIGHT` (10000), above the sum of the other soft
    terms, so every period that can be filled is filled.

    ``stop_at_first_feasible`` stops as soon as hard 0 is reached
    (``stop.target_score = (0, -inf)``). Do not combine it with a selection relaxing
    `unassigned_lessons_cost` — a solution that drops every lesson is hard 0
    too and would stop there.

    ``full_assert`` re-verifies every incremental score against a full recompute
    (a debugging aid; much slower).

    With ``constraints``, a parameter set away from its default whose costs the selection
    leaves out is refused with ValueError (`models.parameter_uses`): the solve would ignore
    it. The default fast path scores every cost, ``weights`` of 0 included.

    The returned dict follows API_SPEC.md's response shape (status/lessons/
    objective_value/best_objective_bound/wall_time_seconds/penalties/notes).
    In canonical mode penalties are the raw soft counts keyed by the soft
    constraint names and objective_value the weighted penalty sum — the same
    unit as the cpsat backend.
    """
    constraints = _read_once(constraints)
    canonical = _check_mode(mode, weights, constraints)

    cfg = solver_config(
        canon.SolverConfig if canonical else SolverConfig,
        _resolve_config(config, canonical=canonical),
        time_limit_seconds=time_limit_seconds,
        random_seed=random_seed,
        parallel_solver_count=parallel_solver_count,
        stop_at_first_feasible=stop_at_first_feasible,
        full_assert=full_assert,
        on_new_best=on_new_best,
    )
    if weights is not None:
        cfg.cost.weights = _fast_path_weights(weights)
    # weights= / config.cost.weights at the defaults (e.g. a full default dict) are harmless next to a
    # selection; anything else would be silently ignored, so it raises.
    if canonical:
        _check_selection_weights(constraints, cfg.cost.weights)
    _check_initial(initial_solution)

    if canonical:
        converted = convert_problem(problem)
        if initial_solution is not None:
            inject_solution(converted, initial_solution["lessons"])
        unassigned_weight = None
        if constraints is None:
            # Default: the monolithic incremental calculator's fast path.
            report_weights = cfg.cost.weights
            start = time.perf_counter()
            canon.Solver(cfg).solve(converted.table)
            wall = time.perf_counter() - start
        else:
            # Plugin path: search with the assembled calculator; the rescoring
            # weights (convert_solution's objective_value) mirror the selection.
            calculator, report_weights, unassigned_weight = _assemble_plugin(constraints)
            # After the picks' own checks (_assemble_plugin), so a bad pick is refused for what it is.
            require_costs(parameter_uses(problem), _picks_of(constraints))
            start = time.perf_counter()
            canon.Solver(cfg).solve(converted.table, calculator)
            wall = time.perf_counter() - start
        return convert_solution(
            converted, wall_time_seconds=wall, unassigned_weight=unassigned_weight, weights=report_weights
        )

    converted = quickstart.convert_problem(problem)
    if initial_solution is not None:
        quickstart.inject_solution(converted, initial_solution["lessons"])
    start = time.perf_counter()
    Solver(cfg).solve(converted.table)
    wall = time.perf_counter() - start
    return quickstart.convert_solution(converted, wall_time_seconds=wall)
