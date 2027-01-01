"""Order picking: which trolley picks which order items, and in which order, with the shortest walk and few split
orders.

The decision is each trolley's ordered `pick_task_indices`. `trolley_index`, `previous_pick_task` and
`next_pick_task` of a pick task are derived from the lists. The layout is the solution's `warehouse`: a grid of
shelvings, or named locations with a walking-distance table (`Warehouse.from_distances`). At the default
weights::

  hard = -(missing trolley buckets)
  soft = -(meters walked, the way back included
           + 1000 x (order, trolley) pairs)

Weights come from the constraints of a solve (`optimaru.order_picking.constraints`); `constraint_info()` lists
them with their defaults.

Usage::

    import optimaru.order_picking as op

    solution = op.generate_demo_data()
    solution = op.solve(solution, time_limit_seconds=5.0, random_seed=0)
    print(solution.score, solution.routes())

The pydantic request and response models (JSON in and out) are in `optimaru.order_picking.models`.
"""

from typing import Unpack, overload

from .. import _api
from .._config import grouped as _grouped
from .._models import SolveRequest as _SolveRequest
from .._models import solve_as_request as _solve_as_request
from .._solve import SolveKeywords, solve_in_place, solver_config
from ._core import (
    ConstraintInfo,
    Order,
    OrderPickingSolution,
    PickTask,
    Score,
    Side,
    Solver,
    SolverConfig,
    Trolley,
    Warehouse,
    WarehouseLocation,
    build_demo_data,  # the name before 0.5.1
    calculate_distance,
    calculate_score,
    constraint_costs,
    constraint_info,
    distance_to_travel,
    explain_placements,
    generate_demo_data,
    list_constraints,
    recommend_placements,
    update_shadow_variables,
)
from .models import OrderPickingRequest, OrderPickingResponse, disruption, solve_request, with_initial_solution

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "ConstraintInfo",
    "Order",
    "OrderPickingSolution",
    "PickTask",
    "Score",
    "Side",
    "Solver",
    "SolverConfig",
    "Trolley",
    "Warehouse",
    "WarehouseLocation",
    "calculate_distance",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "disruption",
    "distance_to_travel",
    "explain_placements",
    "generate_demo_data",
    "list_constraints",
    "recommend_placements",
    "solve",
    "solve_request",
    "update_shadow_variables",
    "with_initial_solution",
]


def _solve_model(problem, **keywords):
    """`solve` for a request model: a copy with these settings, through `solve_request`."""

    def with_settings(request, fields):
        _SolveRequest(**fields)  # model_copy does not validate: the same checks as when a request is built
        own = fields.pop("solver_parameters", {})
        if own:  # by group, on top of the request's own
            merged = {group: dict(settings) for group, settings in request.solver_parameters.items()}
            for group, settings in own.items():
                merged.setdefault(group, {}).update(settings)
            fields["solver_parameters"] = merged
        return request.model_copy(update=fields)

    return _solve_as_request(solve_request, with_settings, problem, **keywords)


@overload
def solve(solution: OrderPickingSolution, **keywords: Unpack[SolveKeywords[SolverConfig]]) -> OrderPickingSolution: ...
@overload
def solve(solution: OrderPickingRequest, **keywords: Unpack[SolveKeywords[SolverConfig]]) -> OrderPickingResponse: ...
@_api.compiled_solve(OrderPickingRequest, _solve_model)
def solve(
    solution: "OrderPickingSolution | OrderPickingRequest",
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best=None,
    config: SolverConfig | None = None,
    constraints=None,
) -> "OrderPickingSolution | OrderPickingResponse":
    """Solve an `OrderPickingSolution` in place and return it.

    A `models.OrderPickingRequest` is not changed: a new `models.OrderPickingResponse` comes back. The keywords
    replace the request's own settings, and so do the values of ``config`` that differ from the defaults.
    ``on_new_best`` is refused for a request. With an optimaru API key set, a request is solved on the API.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``full_assert`` checks every incremental score
    against a full recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.order_picking.constraints`), None = the defaults::

        from optimaru.order_picking.constraints import get_constraints
        op.solve(solution, constraints=get_constraints())
    """
    if not isinstance(solution, OrderPickingSolution):
        raise TypeError(
            f"solution must be an OrderPickingSolution or a models.OrderPickingRequest, which models.solve_request solves too: {type(solution)!r}"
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
    solve_in_place(Solver(cfg), solution, constraints)
    return solution
