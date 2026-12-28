"""Container loading: which box goes into which container (pallet, rack bay, vehicle, carton), and where it stands.

The decision is each container's loading order, `Container.items` (item indices). A decoder derives from it
where every item stands: `Item.container`, `x`, `y`, `z` and the placed size are outputs. At the default
weights::

  hard = -(required items without a place, by priority
           + weight above a container's max_weight
           + weight on an item above its max_load_on_top
           + broken stacking rules and layer limits
           + items blocking one that leaves earlier
           + items outside their stop's zone
           + centre of gravity beyond its limits, in percent
           + pairs a segregation rule keeps apart
           + axle loads above their limits
           + all-or-none groups loaded in part
           + one-container groups in several containers)
  soft = -(cost of the containers in use
           + optional items left out, by priority
           + containers a group is in beyond its first)

Three soft costs are off until picked with a weight: `used_length_cost`, `load_balance_cost` and
`shipping_cost`.

Weights come from the constraints of a solve (`optimaru.container_loading.constraints`); `constraint_info()`
lists them with their defaults.

Usage::

    import optimaru.container_loading as cl

    problem = cl.ContainerLoadingProblem(
        containers=[cl.Container("pallet-1", 1200, 800, 1500), cl.Container("pallet-2", 1200, 800, 1500)],
        items=[cl.Item(f"box-{i}", 400, 300, 300, weight=6000) for i in range(30)],
    )
    cl.solve(problem, time_limit_seconds=2.0, random_seed=0)
    print(problem.score, problem.containers_used())
    for item in problem.items:
        print(item.id, item.container, (item.x, item.y, item.z))

`problem.items` and `problem.containers` return copies: write loading orders with
``problem.set_loading([...])``. The pydantic models (JSON in and out) are in
`optimaru.container_loading.models`.
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    ConstraintInfo,
    Container,
    ContainerLoadingProblem,
    Item,
    RateBreak,
    RateTable,
    Rotation,
    Score,
    Solver,
    SolverConfig,
    calculate_score,
    constraint_costs,
    constraint_info,
    explain_placements,
    generate_demo_data,
    list_constraints,
    recommend_placements,
    update_placements,
)
from .constraints import get_constraints as _get_constraints
from .models import ContainerLoadingProblemModel, disruption, solve_request, solved_model, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "ConstraintInfo",
    "Container",
    "ContainerLoadingProblem",
    "Item",
    "RateBreak",
    "RateTable",
    "Rotation",
    "Score",
    "Solver",
    "SolverConfig",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "disruption",
    "explain_placements",
    "generate_demo_data",
    "list_constraints",
    "recommend_placements",
    "solve",
    "solve_request",
    "update_placements",
    "with_initial_solution",
]


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("container-loading", ContainerLoadingProblemModel)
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

    A `ContainerLoadingProblem` is solved in place; a `models.ContainerLoadingProblemModel` is not changed: a
    new solved model comes back. The score is ``.score`` (``.hard``, ``.soft``) of the engine object,
    ``score_hard`` / ``score_soft`` of the model.

    The solve starts from the loading orders of the problem (a model's `initial_items`, or the `items` of a
    solved model) and constructs only the items no container lists.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it. A
    time limit of 0 returns the construction unchanged. ``stop_at_first_feasible`` stops as soon as hard is 0.
    ``on_new_best(step, score)`` is called on every new best solution. ``full_assert`` checks every incremental
    score against a full recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.container_loading.constraints`), None = the defaults::

        from optimaru.container_loading.constraints import get_constraints
        cl.solve(problem, constraints=get_constraints())

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`).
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
    if isinstance(problem, ContainerLoadingProblem):
        solve_in_place(Solver(cfg), problem, constraints)
        return problem
    if isinstance(problem, ContainerLoadingProblemModel):
        core = problem.to_core()
        constraints = check_parameters(
            _parameter_uses(problem),
            constraints,
            _get_constraints,
            lambda picks: constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(problem, plan),
        )
        solve_in_place(Solver(cfg), core, constraints)
        return solved_model(problem, core)  # the inputs (initial_items, quantity) stay on the result
    raise TypeError(
        f"problem must be a ContainerLoadingProblem or a models.ContainerLoadingProblemModel: {type(problem)!r}"
    )
