"""Bin packing: put every item into one of n identical bins and use as few bins as possible, with optional item
colours and conflict pairs.

The decision is `Item.bin`, a 0-based bin index (-1 = unassigned). At the default weights::

  hard = -(load above the capacity
           + items beyond the first of their colour in a bin
           + conflict pairs sharing a bin)
  soft = -(bins in use)

Weights come from the constraints of a solve (`optimaru.bin_packing.constraints`); `constraint_info()` lists
them with their defaults.

Usage::

    import optimaru.bin_packing as bp

    problem = bp.BinPackingProblem(10, [bp.Item("A", 8), bp.Item("B", 7), bp.Item("C", 3), bp.Item("D", 2)])
    bp.solve(problem, time_limit_seconds=1.0, random_seed=42)
    print(problem.score, problem.bins_used(), problem.bin_loads())

`problem.items` returns copies: write bins with ``problem.set_assignment([...])``. The JSON contract is
`optimaru.bin_packing.models` (pydantic).
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    BinPackingProblem,
    ConstraintInfo,
    Item,
    Score,
    Solver,
    SolverConfig,
    calculate_score,
    constraint_costs,
    constraint_info,
    explain_placements,
    list_constraints,
    recommend_placements,
)
from .constraints import get_constraints as _get_constraints
from .models import BinPackingProblemModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "BinPackingProblem",
    "ConstraintInfo",
    "Item",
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


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("bin-packing", BinPackingProblemModel)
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

    A `BinPackingProblem` is solved in place; a `models.BinPackingProblemModel` is not changed: a new solved
    model comes back. The score is ``.score`` (``.hard``, ``.soft``) of the result.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it. A
    time limit of 0 returns the construction (or a complete warm start) unchanged. ``stop_at_first_feasible``
    stops as soon as hard is 0. ``on_new_best(step, score)`` is called on every new best solution.
    ``full_assert`` checks every incremental score against a full recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.bin_packing.constraints`), None = the defaults::

        from optimaru.bin_packing.constraints import get_constraints
        bp.solve(problem, constraints=get_constraints())

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`); an engine object is solved as it is.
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
    if isinstance(problem, BinPackingProblem):
        solve_in_place(Solver(cfg), problem, constraints)
        return problem
    if isinstance(problem, BinPackingProblemModel):
        core = problem.to_core()
        constraints = check_parameters(
            _parameter_uses(problem),
            constraints,
            _get_constraints,
            lambda picks: constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(problem, plan),
        )
        solve_in_place(Solver(cfg), core, constraints)
        return BinPackingProblemModel.from_core(core)
    raise TypeError(f"problem must be a BinPackingProblem or a models.BinPackingProblemModel: {type(problem)!r}")
