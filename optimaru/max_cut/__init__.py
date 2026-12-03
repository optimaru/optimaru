"""Max-Cut — Python wrapper of the C++ solver on the optimaru engine.

Weighted Max-Cut with fixed vertex sides, same-side and different-side pairs,
side-size bounds and an optional balance term: one assignment-shape decision variable (the
side, 0 or 1) per vertex; a fixed vertex is pinned and never moves.

Score, at the default weights:
  hard = -(fixed vertices off their side + split same-side pairs
           + different-side pairs left together + side-size shortfall/excess)
  soft = +(cut weight)                         # cut_weight_cost is a reward
(`partition_imbalance_cost` is an opt-in objective: default weight 0.) The
problem carries no weights: change one through a constraint selection, e.g.::

    picks = [
        PartitionImbalanceCost(weight=2) if spec.name == "partition_imbalance_cost" else spec
        for spec in get_constraints()
    ]
    solve(problem, constraints=picks)

See `optimaru.max_cut.constraints`; `constraint_info()` lists every constraint with its
default level and weight.

Basic usage::

    from optimaru import max_cut
    from optimaru.max_cut.models import MaxCutProblemModel

    problem = MaxCutProblemModel.model_validate(data)
    problem = max_cut.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new, solved model
    core = problem.to_core(); max_cut.solve(core)   # or the engine object, solved in place

`solve`, `calculate_score` and `constraint_costs` take the pydantic model or the engine
object (`MaxCutProblem`, `models.MaxCutProblemModel.to_core()`). `calculate_score` and
`constraint_costs` need a complete partition (every vertex on side 0 or 1) and raise
ValueError on a partial one; `solve` fills in the missing sides.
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
    """The engine object of `problem`, refusing a partial partition.

    The engine stores -1 for a vertex missing from `partition`, which has its own
    rules (it is in no side); rather than score such a partition in a way a caller may
    not expect, scoring needs every vertex on a side.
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
    """Raw cost of every constraint, before weight / exponent / offset / level.

    ``{key: {"costs": [...], "weight", "exponent", "offset", "clip", "global",
    "level", "reward", "level_flippable", "name", "label", ...}}``: None = the default
    constraints in `list_constraints()` order; a pick list (as for `solve`) scores exactly
    those picks, each entry carrying its pick's knobs, the k-th pick of a name keyed
    ``"<name>#<k>"``. The four unit constraints (fixed, same-side, different-side, size
    bounds) report ``[side 0, side 1]``; the imbalance and the cut one total each. `constraints.score()`
    turns it into a score. Raises ValueError on a partial partition.
    """
    return _constraint_costs(_complete_core_of(problem), constraints)


# Recommend and explain placements (optimaru._placements): they take the model or the engine object.
recommend_placements, explain_placements = _wrap_placements(
    _core_of, _recommend_placements, _explain_placements, __name__
)


def calculate_score(problem, constraints=None):
    """Score the current partition: the default constraints (the C++ full recompute) or a selection.

    With ``constraints`` the score is ``constraints.score(constraint_costs(problem), constraints)``
    (a ``constraints.Score(hard, soft)`` named tuple); without, the engine `Score`. A model gets its
    ``cut_weight``, ``score_hard`` and ``score_soft`` filled in; an engine object its ``score``
    (default constraints only). Raises ValueError on a partial partition.
    """
    core = _complete_core_of(problem)
    result = _calculate_score(core) if constraints is None else _score(_constraint_costs(core), constraints)
    if isinstance(problem, MaxCutProblemModel):
        problem.cut_weight = core.cut_weight()
        problem.score_hard, problem.score_soft = result.hard, result.soft
    return result


# solve() returns what it was given: the compiled problem, or its pydantic model.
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
    """Solve `problem` and return it, solved.

    `problem` is the engine object (solved in place; the server path is ``to_core()`` ->
    ``solve`` -> ``from_core()``) or the pydantic model (converted, solved, and returned as a
    new model with the partition, cut weight, score and ``warm_start=False`` filled in; the one
    passed in is left as it was).

    The score is on the result: ``problem.score`` (`Score`) on the engine object,
    ``score_hard`` / ``score_soft`` on the model.

    The start partition: vertex i takes side ``i % 2``, a fixed vertex its
    fixed side, and with ``warm_start`` the given partition overrides both (see
    `with_initial_solution`). Under exact size bounds (``min_partition_size ==
    max_partition_size``) the search only swaps sides, so the start's side sizes are kept.

    ``config`` becomes the base settings (None = engine defaults: 30 s budget, ALNS on).
    Explicit keyword arguments override config. A zero time budget
    (``time_limit_seconds=0``) returns the start partition unchanged, scored;
    ``SolverConfig.step_count_limit = N`` bounds the search to N steps (0 = no step
    limit). ``stop_at_first_feasible`` stops as soon as hard 0 is reached.
    ``on_new_best(step, score)`` is called on every new best solution.

    ``full_assert`` re-verifies every incremental score against a full recompute
    (a debugging aid; much slower).

    ``constraints`` picks the cost function directly (see `optimaru.max_cut.constraints`); only the
    listed constraints are scored, a name picked several times once per pick, and the solve
    is single-start (``parallel_solver_count`` is ignored there). None uses every default
    constraint at its default weight::

        from optimaru.max_cut.constraints import get_constraints
        problem = max_cut.solve(problem, constraints=get_constraints())

    A model that sets a parameter whose costs the constraints leave out is refused with
    ValueError (`models.parameter_uses`): the solve would not score it. A compiled problem is
    not checked.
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
        # A model is not solved in place: the caller's stays the problem it was. A copy
        # updated from the core, not from_core(): the copy keeps the model's own fields
        # and their order, which the core does not carry.
        solved = problem.model_copy(deep=True)
        solved._update_from_core(core)
        return solved
    return problem
