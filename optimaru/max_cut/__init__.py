"""Max-Cut: split the vertices of a graph into two sides so that the edges between them weigh as much as possible,
with fixed vertices, pairs that belong together or apart, side-size bounds and an optional balance term.

The decision is the side of every vertex, 0 or 1. A fixed vertex never moves. At the default weights::

  hard = -(fixed vertices off their side + split same-side pairs
           + different-side pairs left together + side-size shortfall and excess)
  soft = +(cut weight)

Weights come from the constraints of a solve (`optimaru.max_cut.constraints`); `constraint_info()` lists them
with their defaults. `partition_imbalance_cost` has weight 0: give it one to balance the sides.

Usage::

    from optimaru import max_cut
    from optimaru.max_cut.models import MaxCutProblemModel

    problem = MaxCutProblemModel.model_validate(data)
    problem = max_cut.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new, solved model
    core = problem.to_core(); max_cut.solve(core)   # or the engine object, solved in place

`solve`, `calculate_score` and `constraint_costs` take the model or the engine object. The last two raise
ValueError for a partial partition; `solve` fills in the missing sides.
"""

from __future__ import annotations

from typing import Any, TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._placements import wrap as _wrap_placements
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    ConstraintInfo,
    Edge,
    MaxCutProblem,
    Score,
    Solver,
    SolverConfig,
    VertexPair,
    constraint_info,
    list_constraints,
)
from ._core import calculate_score as _calculate_score
from ._core import constraint_costs as _constraint_costs
from ._core import explain_placements as _explain_placements
from ._core import recommend_placements as _recommend_placements
from .constraints import get_constraints as _get_constraints
from .constraints import score as _score
from .models import MaxCutProblemModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "ConstraintInfo",
    "Edge",
    "MaxCutProblem",
    "MaxCutProblemModel",
    "Score",
    "Solver",
    "SolverConfig",
    "VertexPair",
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


def _core_of(problem) -> MaxCutProblem:
    if isinstance(problem, MaxCutProblemModel):
        return problem.to_core()
    if isinstance(problem, MaxCutProblem):
        return problem
    raise TypeError(f"problem must be a MaxCutProblemModel or a MaxCutProblem: {type(problem)!r}")


def _complete_core_of(problem) -> MaxCutProblem:
    """The engine object of `problem`; ValueError when a vertex has no side. The engine has a rule of its own for
    those (`_core.calculate_score`), which a caller may not expect.
    """
    core = _core_of(problem)
    if not core.is_complete():
        sides = core.assignment()
        missing = [vertex for vertex, side in zip(core.vertex_ids, sides, strict=True) if side < 0]
        raise ValueError(
            f"the partition is partial: {len(missing)} vertex(es) without a side, e.g. {missing[:5]}; "
            "scoring needs every vertex on side 0 or 1 (solve fills them in)"
        )
    return core


def constraint_costs(problem, constraints=None) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in `list_constraints()` order.

    ``{key: {"costs": [...], "weight", "exponent", "offset", "clip", "global", "level", "reward",
    "level_flippable", "name", "label", ...}}``: ``[side 0, side 1]`` for the fixed, same-side, different-side
    and size constraints, one total for the imbalance and the cut. Raises ValueError for a partial partition.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key ``"<name>#<k>"``. `constraints.score()` turns it into a score.
    """
    return _constraint_costs(_complete_core_of(problem), constraints)


# Recommend and explain placements (optimaru._placements): they take the model or the engine object.
recommend_placements, explain_placements = _wrap_placements(
    _core_of, _recommend_placements, _explain_placements, __name__
)


def calculate_score(problem, constraints=None):
    """Score the current partition with the default constraints (`Score`) or with ``constraints``
    (``constraints.Score``).

    A model gets its ``cut_weight``, ``score_hard`` and ``score_soft`` filled in; an engine object its
    ``score``, with the default constraints only. Raises ValueError for a partial partition.
    """
    core = _complete_core_of(problem)
    result = _calculate_score(core) if constraints is None else _score(_constraint_costs(core), constraints)
    if isinstance(problem, MaxCutProblemModel):
        problem.cut_weight = core.cut_weight()
        problem.score_hard, problem.score_soft = result.hard, result.soft
    return result


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("max-cut", MaxCutProblemModel)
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

    A `MaxCutProblem` is solved in place; a `models.MaxCutProblemModel` is not changed: a new solved model comes
    back. The score is ``.score`` (``.hard``, ``.soft``) of the engine object, ``score_hard`` / ``score_soft``
    of the model.

    The search starts with vertex i on side ``i % 2`` and every fixed vertex on its side; with ``warm_start``
    the given sides are kept (see `with_initial_solution`). With exact size bounds (``min_partition_size ==
    max_partition_size``) the search only swaps, so the side sizes of the start stay.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it. A
    time limit of 0 returns the start partition unchanged. ``stop_at_first_feasible`` stops as soon as hard is
    0. ``on_new_best(step, score)`` is called on every new best solution. ``full_assert`` checks every
    incremental score against a full recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.max_cut.constraints`), None = the defaults::

        from optimaru.max_cut.constraints import get_constraints
        problem = max_cut.solve(problem, constraints=get_constraints())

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
    if isinstance(problem, MaxCutProblemModel):
        constraints = check_parameters(
            _parameter_uses(problem),
            constraints,
            _get_constraints,
            lambda picks: _constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(problem, plan),
        )
    solve_in_place(Solver(cfg), core, constraints)
    if isinstance(problem, MaxCutProblemModel):
        # A copy, so that the caller's model stays as it was and the result keeps the fields and the order the
        # core does not carry.
        solved = problem.model_copy(deep=True)
        solved._update_from_core(core)
        return solved
    return problem
