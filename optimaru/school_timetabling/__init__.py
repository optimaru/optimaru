"""School timetabling: give every weekly period of every course a time slot, without clashes of classes, teachers
or special rooms and with few gaps.

A `Timetable` is problem and solution in one object, and each lesson's ``slot`` is the decision (-1 =
unassigned). `convert_problem` builds one from the `TimetableProblem` JSON, `solve` solves it in place, and
`convert_solution` turns it back into the `Timetable` JSON::

    import optimaru.school_timetabling as st

    converted = st.convert_problem(problem_dict)
    st.solve(converted.table, time_limit_seconds=10.0, random_seed=42)
    result = st.convert_solution(converted)
    print(result["status"], result["penalties"], result["notes"])

`solve_request` does all of it for a pydantic request (`models.TimetableRequest`) and returns a
`models.TimetableResultModel`; `with_initial_solution(request, result)` resumes from an earlier result.

The cost function is the default constraints; `config.cost.weights` changes the weights of the soft ones,
``constraints=`` picks others (see `optimaru.school_timetabling.constraints`)::

    from optimaru.school_timetabling.constraints import TeacherGapCost, get_constraints

    picks = [TeacherGapCost(weight=40) if c.name == "teacher_gap_cost" else c for c in get_constraints()]
    st.solve(converted.table, constraints=picks)
    result = st.convert_solution(converted, constraints=picks)

`constraint_info()` lists every constraint with its default level and weight.

This is the canonical domain: the same constraints, under the same names, as the CP-SAT reference in
benchmarks/school-timetabling/cpsat. `optimaru.school_timetabling.quickstart` is a smaller, approximate model
with its own classes and `solve`; a request reaches it with ``mode="quickstart"``.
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
#: The raw cost of every constraint of a `Timetable`, before weight, exponent, offset and level, by name in
#: list_constraints() order.
constraint_costs = canon.constraint_costs
explain_placements = canon.explain_placements
recommend_placements = canon.recommend_placements
# The settings by stage of the solve (optimaru._config).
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
    """Refuse changed `config.cost.weights` (an `ObjectiveWeights` or None) next to a selection, which has its own
    weights.
    """
    if constraints is None or weights is None:
        return
    if _soft_weights(weights) != _soft_weights():
        raise ValueError(
            "weights / config.cost.weights apply to a solve without constraints= only; with it, give each pick its weight"
        )


def _request_of(model, fields) -> TimetableRequest:
    """The request for `model` with the settings of a ``solve`` call (`optimaru._models.request_settings`).

    Changed ``config.cost.weights`` arrive as the compiled `ObjectiveWeights`, which JSON cannot hold. They
    become the request's ``weights``: each weight that differs from its default, by constraint name.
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
    """`solve` for the problem model, through `solve_request`."""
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
    """Solve `table` and return it solved.

    A `Timetable` (from `convert_problem`) is solved in place; its score is ``table.score``. A
    `models.TimetableProblemModel` is not changed: it is solved as a request (`solve_request`) and a new
    `models.TimetableResultModel` comes back. ``on_new_best`` is refused for a model, and with an optimaru API
    key set a model is solved on the API.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``on_new_best(step, score)`` is called on every new
    best solution. ``full_assert`` checks every incremental score against a full recompute (debugging, much
    slower).

    Lessons that already have a slot are where the search starts (`inject_solution` writes an earlier result
    onto the table); the others are placed by the construction. Pinned lessons (`fixed_slots`) never move.

    ``constraints`` is the cost function (see `optimaru.school_timetabling.constraints`): only the listed ones
    are scored, and an empty list raises ValueError. None = the defaults, the soft ones at
    ``config.cost.weights``. With a selection those weights must stay at their defaults (ValueError), because
    each pick has its own. Pass the same selection to `convert_solution`.

    Lessons can end unassigned only when the selection makes `unassigned_lessons_cost` soft (partial
    timetabling) or leaves it out. Give a soft pick `UNASSIGNED_LESSONS_SOFT_WEIGHT` (10000), above the other
    soft costs, so that every period that fits is placed. Do not combine it with ``stop_at_first_feasible``: a
    timetable without any lesson has hard 0 too.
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
        picks = get_constraints(constraints)
        DecomposedCalculator(picks)  # built for its checks alone: they come before the next line's
        _check_selection_weights(constraints, cfg.cost.weights)
        Solver(cfg).solve_with_constraints(table, picks)
    return table
