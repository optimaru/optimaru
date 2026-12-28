"""Knapsack: select the most valuable items that fit the capacity, with extra resource capacities, mandatory and
forbidden items, selection groups and item dependencies.

The decision is `Item.selected` (1 = selected, 0 = not). At the default weights::

  hard = -(weight over the capacity + resource overflow + mandatory items left out
           + forbidden items selected + selection-group shortfall and excess
           + unmet item dependencies)
  soft = +(selected value)

Weights come from the constraints of a solve (`optimaru.knapsack.constraints`); `constraint_info()` lists them
with their defaults.

Usage::

    from optimaru import knapsack
    from optimaru.knapsack.models import KnapsackProblemModel

    problem = KnapsackProblemModel.model_validate(data)
    solved = knapsack.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new, solved model
    core = problem.to_core(); knapsack.solve(core)                     # or the engine object, in place

`solve`, `calculate_score` and `constraint_costs` take the model or the engine object.
"""

from __future__ import annotations

from typing import Any, TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._placements import wrap as _wrap_placements
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    ConstraintInfo,
    Item,
    KnapsackProblem,
    Resource,
    Score,
    SelectionGroup,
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
from .models import KnapsackProblemModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "ConstraintInfo",
    "Item",
    "KnapsackProblem",
    "KnapsackProblemModel",
    "Resource",
    "Score",
    "SelectionGroup",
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


def _core_of(problem) -> KnapsackProblem:
    if isinstance(problem, KnapsackProblemModel):
        return problem.to_core()
    if isinstance(problem, KnapsackProblem):
        return problem
    raise TypeError(f"problem must be a KnapsackProblemModel or a KnapsackProblem: {type(problem)!r}")


def constraint_costs(problem, constraints=None) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in `list_constraints()` order.

    ``{key: {"costs": [total], "weight", "exponent", "offset", "clip", "global", "level", "reward",
    "level_flippable", "name", "label", ...}}``: every knapsack constraint is global and has one total.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key ``"<name>#<k>"``. `constraints.score()` turns it into a score.
    """
    return _constraint_costs(_core_of(problem), constraints)


# Recommend and explain placements (optimaru._placements): they take the model or the engine object.
recommend_placements, explain_placements = _wrap_placements(
    _core_of, _recommend_placements, _explain_placements, __name__
)


def calculate_score(problem, constraints=None):
    """Score the current selection with the default constraints (`Score`) or with ``constraints``
    (``constraints.Score``).

    A model gets its ``total_weight``, ``total_value``, ``score_hard`` and ``score_soft`` filled in; an engine
    object its ``score``, with the default constraints only.
    """
    core = _core_of(problem)
    result = _calculate_score(core) if constraints is None else _score(_constraint_costs(core), constraints)
    if isinstance(problem, KnapsackProblemModel):
        problem.total_weight = core.total_weight()
        problem.total_value = core.total_value()
        problem.score_hard, problem.score_soft = result.hard, result.soft
    return result


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("knapsack", KnapsackProblemModel)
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

    A `KnapsackProblem` is solved in place; a `models.KnapsackProblemModel` is not changed: a new solved model
    comes back. The score is ``.score`` (``.hard``, ``.soft``) of the engine object, ``score_hard`` /
    ``score_soft`` of the model.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it. A
    time limit of 0 returns the construction (or a warm start) unchanged. ``stop_at_first_feasible`` stops as
    soon as hard is 0. ``on_new_best(step, score)`` is called on every new best solution. ``full_assert`` checks
    every incremental score against a full recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.knapsack.constraints`), None = the defaults::

        from optimaru.knapsack.constraints import get_constraints
        solved = knapsack.solve(problem, constraints=get_constraints())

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
    if isinstance(problem, KnapsackProblemModel):
        constraints = check_parameters(
            _parameter_uses(problem),
            constraints,
            _get_constraints,
            lambda picks: _constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(problem, plan),
        )
    solve_in_place(Solver(cfg), core, constraints)
    if isinstance(problem, KnapsackProblemModel):
        # A copy, so that the caller's model stays as it was and the result keeps the fields and the order the
        # core does not carry.
        solved = problem.model_copy(deep=True)
        solved._update_from_core(core)
        return solved
    return problem
