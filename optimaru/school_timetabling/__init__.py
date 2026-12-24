"""School timetabling — Python wrapper of the C++ solver on the optimaru engine.

`Lesson`, `Timetable`, `ObjectiveWeights`, `Score`, `Solver`, `SolverConfig`,
`DecomposedCalculator`, `calculate_score`, `constraint_costs` and `prepare` come from
the compiled C++ core: the canonical domain (`st::canon`), which implements every hard
and soft constraint of the CP-SAT reference (benchmarks/school-timetabling/cpsat) with
its validator's semantics, under the same names. A `Timetable` is problem and solution
in one object; each lesson's ``slot`` is the decision. `convert_problem` builds one
from API_SPEC.md's `TimetableProblem` JSON, `solve(table, ...)` solves it in place and
returns it, and `convert_solution` turns the result back into the canonical
`Timetable` JSON::

    import optimaru.school_timetabling as st

    converted = st.convert_problem(problem_dict)
    st.solve(converted.table, time_limit_seconds=10.0, random_seed=42)
    result = st.convert_solution(converted)
    print(result["status"], result["penalties"], result["notes"])

`solve_request` does all of it for a pydantic request (`models.TimetableRequest`: the
problem with the settings of one solve) and returns a `models.TimetableResultModel`;
`with_initial_solution(request, result)` resumes from an earlier result.

The cost function is the default constraints (each at its default weight;
`config.cost.weights` re-weights the soft ones); ``constraints=`` picks it instead (see `optimaru.school_timetabling.constraints`)::

    from optimaru.school_timetabling.constraints import TeacherGapCost, get_constraints

    picks = [TeacherGapCost(weight=40) if c.name == "teacher_gap_cost" else c for c in get_constraints()]
    st.solve(converted.table, constraints=picks)
    result = st.convert_solution(converted, constraints=picks)

`constraint_info()` lists every constraint with its default level and weight, and
`constraint_costs(table)` the raw per-constraint costs of a `Timetable`.

The approximate quickstart domain (7 teacher/class/room terms, slotRoom composite
encoding) has its own classes and `solve` in `optimaru.school_timetabling.quickstart`;
a request reaches it with ``mode="quickstart"``.
"""

from .. import _api
from .._config import grouped as _grouped
from .._models import solve_as_request as _solve_as_request
from .._solve import solver_config
from . import quickstart
from ._core import ConstraintInfo, Score, canon, constraint_info
from .constraints import (
    UNASSIGNED_LESSONS_SOFT_WEIGHT,
    AvoidedPeriodCost,
    BlockAdjacencyCost,
    ClassConflictCost,
    ClassGapCost,
    Constraint,
    CourseMaxPeriodsPerDayCost,
    DisallowedSlotCost,
    DisruptionCost,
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
)
from .convert import (
    ConvertedProblem,
    OccupancyGroup,
    _soft_weights,
    convert_problem,
    convert_solution,
    inject_solution,
    selection_weights,
)
from .models import (
    TimetableProblemModel,
    TimetableRequest,
    TimetableResultModel,
    _picks_only,
    disruption,
    parameter_uses,
    solve_request,
    with_initial_solution,
)

# The canonical domain, re-exported from the compiled `_core.canon` submodule.
CONSTRAINT_NAMES = canon.CONSTRAINT_NAMES
DecomposedCalculator = canon.DecomposedCalculator
Lesson = canon.Lesson
ObjectiveWeights = canon.ObjectiveWeights
Solver = canon.Solver
Timetable = canon.Timetable
calculate_score = canon.calculate_score
default_calculator = canon.default_calculator
prepare = canon.prepare
#: The raw per-constraint costs of a `Timetable`:
#: ``{name: {costs, weight, exponent, hard, global, level, reward,
#: level_flippable, name, label}}``, in list_constraints() order.
constraint_costs = canon.constraint_costs
explain_placements = canon.explain_placements
recommend_placements = canon.recommend_placements
# The settings by stage of the solve (optimaru._config): config.stop, config.cost, ...
SolverConfig = _grouped(canon.SolverConfig, module=__name__)
del canon

__all__ = [
    "CONSTRAINT_NAMES",
    "UNASSIGNED_LESSONS_SOFT_WEIGHT",
    "AvoidedPeriodCost",
    "BlockAdjacencyCost",
    "ClassConflictCost",
    "ClassGapCost",
    "Constraint",
    "ConstraintInfo",
    "ConvertedProblem",
    "CourseMaxPeriodsPerDayCost",
    "DecomposedCalculator",
    "DisallowedSlotCost",
    "DisruptionCost",
    "FixedSlotsCost",
    "Lesson",
    "NonPreferredPeriodCost",
    "ObjectiveWeights",
    "OccupancyGroup",
    "ParallelGroupsCost",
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
    "Timetable",
    "UnassignedLessonsCost",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "convert_problem",
    "convert_solution",
    "default_calculator",
    "disruption",
    "explain_placements",
    "get_constraints",
    "inject_solution",
    "list_constraints",
    "parameter_uses",
    "prepare",
    "quickstart",
    "recommend_placements",
    "selection_weights",
    "solve",
    "solve_request",
    "with_initial_solution",
]


def _check_selection_weights(constraints, weights) -> None:
    """Refuse `config.cost.weights` other than the defaults next to a selection: a selection carries its own.

    `weights` is a `ObjectiveWeights` (`config.cost.weights`), or None.
    """
    if constraints is None or weights is None:
        return
    if _soft_weights(weights) != _soft_weights():
        raise ValueError(
            "weights / config.cost.weights apply to a solve without constraints= only; with it, give each pick its weight"
        )


def _request_of(model, fields) -> TimetableRequest:
    """The request for `model` with the settings of a ``solve`` call (`optimaru._models.request_settings`).

    Changed ``config.cost.weights`` come among the solver parameters as the compiled
    `ObjectiveWeights`, which JSON cannot carry: a request that holds it solves here and
    cannot be sent to the optimaru API. They become the request's ``weights``, which say
    the same: each weight that differs from its default, by constraint name.
    """
    parameters = fields.pop("solver_parameters", {})
    weights = parameters.get("cost", {}).pop("weights", None)
    if weights is not None:
        defaults = _soft_weights()
        fields["weights"] = {name: value for name, value in _soft_weights(weights).items() if value != defaults[name]}
    parameters = {group: settings for group, settings in parameters.items() if settings}
    if parameters:
        fields["solver_parameters"] = parameters
    return TimetableRequest(model_input=model, **fields)


def _solve_model(problem, **keywords):
    """`solve` for the problem model: the request these keywords describe, through `solve_request`."""
    return _solve_as_request(solve_request, _request_of, problem, **keywords)


@_api.compiled_solve(TimetableProblemModel, _solve_model)
def solve(
    table: "Timetable | TimetableProblemModel",
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best=None,
    config: SolverConfig | None = None,
    constraints=None,
) -> "Timetable | TimetableResultModel":
    """High-level API that solves `table` (a `Timetable`, as `convert_problem` builds it) in place and returns it.

    `table` may also be the problem as a pydantic model, a `models.TimetableProblemModel`: it is solved as
    `solve_request` solves the request these keywords describe, and the solution comes back
    as a new `models.TimetableResultModel`; the model is not changed. ``config`` then travels as the
    settings that differ from the defaults (changed ``config.cost.weights`` as the request's
    ``weights``), and ``on_new_best`` is refused (a request has
    no callback). With an optimaru API key set, a model is solved on the API.

    ``config`` becomes the base settings (`SolverConfig`; None = engine defaults, a 30 s
    budget). Explicit keyword arguments override config. ``stop_at_first_feasible`` stops
    as soon as hard 0 is reached (``stop.target_score = (0, -inf)``), ``full_assert``
    re-verifies every incremental score against a full recompute (a debugging aid, much
    slower), and ``on_new_best(step, score)`` is called on every new best.

    Lessons that already hold a slot are where the search starts (a warm start:
    `inject_solution` writes an earlier result onto the table); the others are placed by
    construction. Pinned lessons (`fixed_slots`) are never moved.

    ``constraints`` picks the cost function (see
    `optimaru.school_timetabling.constraints`): a list of specs, such as
    ``get_constraints([...])``; only the listed constraints are scored, an empty list
    raises ValueError, and a constraint picked several times is one instance per pick.
    None takes the default set: every constraint at its default weight (the soft
    ones at ``config.cost.weights``). With a
    selection the search runs on the assembled `DecomposedCalculator`: a pick's
    ``weight=None`` is the component default (``config.cost.weights`` must then stay at
    the defaults: ValueError otherwise), and the search is single-start
    (``parallel_solver_count`` is ignored). `convert_solution(converted,
    constraints=...)` reports the result at the selection's weights.

    Only a selection that demotes `unassigned_lessons_cost` to soft can leave lessons
    unassigned (partial timetabling, the CP-SAT reference's relaxed weekly-period
    counts): the search gains unassign moves. Give that pick
    `UNASSIGNED_LESSONS_SOFT_WEIGHT` (10000), above the sum of the other soft terms, so
    every period that can be filled is filled, and do not combine it with
    ``stop_at_first_feasible``: a solution that drops every lesson is hard 0 too.

    The score is on the result: ``table.score``. `solve_request` is the same solve for a
    `models.TimetableRequest` (JSON in, JSON out), and the one the optimaru API takes.
    """
    if not isinstance(table, Timetable):
        hint = " (pass converted.table)" if isinstance(table, ConvertedProblem) else ""
        raise TypeError(
            f"table must be a Timetable or a models.TimetableProblemModel: {type(table)!r}{hint} "
            "(convert_problem builds one from a problem dict; models.solve_request solves a models.TimetableRequest)"
        )
    cfg = solver_config(
        SolverConfig,
        config,
        time_limit_seconds=time_limit_seconds,
        random_seed=random_seed,
        parallel_solver_count=parallel_solver_count,
        stop_at_first_feasible=stop_at_first_feasible,
        full_assert=full_assert,
        on_new_best=on_new_best,
    )
    if constraints is None:
        Solver(cfg).solve(table)
    else:
        constraints = _picks_only(constraints)
        calculator = DecomposedCalculator(get_constraints(constraints))  # the C++ knob checks first
        _check_selection_weights(constraints, cfg.cost.weights)
        Solver(cfg).solve(table, calculator)
    return table
