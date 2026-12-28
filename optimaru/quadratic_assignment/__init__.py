"""Quadratic assignment: place n facilities on n locations, one each, so that the flow between every pair of
facilities times the distance between their locations is as small as possible, with an optional direct cost per
placement, fixed and forbidden placements and location capacities.

The decision is the location of every facility (`Facility.location`). The search only swaps two facilities, so
every facility always has a location of its own. At the default weights (all 1)::

  hard = -(fixed locations without their facility
           + facilities at a forbidden location
           + demand above location capacities)
  soft = -(direct assignment cost + flow-distance cost)

Weights come from the constraints of a solve (`optimaru.quadratic_assignment.constraints`); `constraint_info()`
lists them with their defaults.

Usage::

    import optimaru.quadratic_assignment as qap
    from optimaru.quadratic_assignment.models import QuadraticAssignmentProblemModel

    problem = QuadraticAssignmentProblemModel.model_validate(data)
    problem = qap.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new, solved model
    core = problem.to_core(); qap.solve(core)   # or the engine object, solved in place

`solve`, `calculate_score` and `constraint_costs` take the model or the engine object. For a model with an empty
location the last two raise ValueError; an engine object may be partial (an unassigned facility adds nothing).
"""

from __future__ import annotations

from typing import Any, TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._placements import wrap as _wrap_placements
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    AcceptorType,
    ConstraintInfo,
    Facility,
    FixedAssignment,
    ForbiddenAssignment,
    Location,
    QuadraticAssignmentProblem,
    Score,
    Solver,
    SolverConfig,
    constraint_info,
    list_constraints,
)
from ._core import calculate_score as _calculate_score
from ._core import constraint_costs as _constraint_costs
from ._core import explain_placements as _explain_placements
from ._core import recommend_placements as _recommend_placements
from .constraints import get_constraints as _get_constraints
from .constraints import score as _score
from .models import QuadraticAssignmentProblemModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "AcceptorType",
    "ConstraintInfo",
    "Facility",
    "FixedAssignment",
    "ForbiddenAssignment",
    "Location",
    "QuadraticAssignmentProblem",
    "QuadraticAssignmentProblemModel",
    "Score",
    "Solver",
    "SolverConfig",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "disruption",
    "explain_placements",
    "list_constraints",
    "recommend_placements",
    "solve",
    "solve_request",
    "with_initial_solution",
]


def _core_of(problem, *, complete: bool = False) -> QuadraticAssignmentProblem:
    if isinstance(problem, QuadraticAssignmentProblemModel):
        if complete and (missing := problem.missing_locations()):
            raise ValueError(f"assignment must cover every location; missing: {missing}")
        return problem.to_core()
    if isinstance(problem, QuadraticAssignmentProblem):
        return problem
    raise TypeError(
        f"problem must be a QuadraticAssignmentProblemModel or a QuadraticAssignmentProblem: {type(problem)!r}"
    )


def constraint_costs(problem, constraints=None) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in `list_constraints()` order.

    ``{key: {"costs": [...], "weight", "exponent", "offset", "clip", "global", "level", "reward",
    "level_flippable", "name", "label", ...}}``: one cost per location for the three side constraints, one total
    for `assignment_cost` and `flow_distance_cost`. ``"units"`` lists the locations a side constraint evaluates
    (the fixed ones, those in a forbidden row, those with a capacity); only these pay a literal offset. Raises
    ValueError for a model with an empty location.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key ``"<name>#<k>"``. `constraints.score()` turns it into a score.
    """
    return _constraint_costs(_core_of(problem, complete=True), constraints)


# Recommend and explain placements (optimaru._placements): they take the model or the engine object.
recommend_placements, explain_placements = _wrap_placements(
    _core_of, _recommend_placements, _explain_placements, __name__
)


def calculate_score(problem, constraints=None):
    """Score the current assignment with the default constraints (`Score`) or with ``constraints``
    (``constraints.Score``).

    A model gets its ``total_cost``, ``score_hard`` and ``score_soft`` filled in; an engine object its
    ``score``, with the default constraints only. Raises ValueError for a model with an empty location.
    """
    core = _core_of(problem, complete=True)
    result = _calculate_score(core) if constraints is None else _score(_constraint_costs(core), constraints)
    if isinstance(problem, QuadraticAssignmentProblemModel):
        problem.total_cost = core.total_cost()
        problem.score_hard, problem.score_soft = result.hard, result.soft
    return result


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("quadratic-assignment", QuadraticAssignmentProblemModel)
def solve(
    problem: _Problem,
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best=None,
    config: SolverConfig | None = None,
    constraints=None,
) -> _Problem:
    """Solve `problem` and return it solved.

    A `QuadraticAssignmentProblem` is solved in place; a `models.QuadraticAssignmentProblemModel` is not
    changed: a new solved model comes back. The score is ``.score`` (``.hard``, ``.soft``) of the engine object,
    ``score_hard`` / ``score_soft`` of the model.

    The search starts with facility i at location i, or with ``warm_start`` from the problem's assignment, which
    must then fill every location (see `with_initial_solution`).

    ``config`` holds the base settings (None = the engine's defaults: 30 s, late acceptance); the other keywords
    override it. A time limit of 0 returns the start unchanged; ``config.stop.step_limit = N`` stops after N
    steps (0 = no limit). ``stop_at_first_feasible`` stops as soon as hard is 0. ``on_new_best(step, score)`` is
    called on every new best solution. ``full_assert`` checks every incremental score against a full recompute
    (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.quadratic_assignment.constraints`), None = the
    defaults::

        from optimaru.quadratic_assignment.constraints import get_constraints
        problem = quadratic_assignment.solve(problem, constraints=get_constraints())

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`); an engine object is not checked.
    """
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
    core = _core_of(problem)
    if isinstance(problem, QuadraticAssignmentProblemModel):
        constraints = check_parameters(
            _parameter_uses(problem),
            constraints,
            _get_constraints,
            lambda picks: _constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(problem, plan),
        )
    solve_in_place(Solver(cfg), core, constraints)
    if isinstance(problem, QuadraticAssignmentProblemModel):
        # A copy, so that the caller's model stays as it was and the result keeps the fields and the order the
        # core does not carry.
        solved = problem.model_copy(deep=True)
        solved._update_from_core(core)
        return solved
    return problem
