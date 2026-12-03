"""Order picking — C++ core with Python helpers.

`Side`, `Warehouse`, `WarehouseLocation`, `Order`, `PickTask`, `Trolley`,
`OrderPickingSolution`, `Score`, `ConstraintInfo`, `Solver`, `SolverConfig`
and the module functions come from the compiled C++ core (`_core`). Each
trolley's ordered `pick_task_indices` list is the decision; `trolley_index` /
`previous_pick_task` / `next_pick_task` on a pick task are derived from the
lists.

The layout is the solution's `warehouse`: a grid of shelvings of any size (by default
5 columns x 3 shelving rows), or named locations with a walking-distance table
(`Warehouse.from_distances`).

Score convention (hard / soft), at the default weights:
  hard = -(missing trolley buckets)                     # trolley_capacity_cost
  soft = -(travel distance in meters                    # distance_from_previous_pick_task_cost
                                                        #   + distance_from_last_pick_task_to_path_origin_cost
           + 1000 x per-order distinct-trolley count)   # order_split_by_trolley_cost
hard 0 == feasible. `constraint_costs(solution)` gives every constraint's raw
per-trolley cost (the only per-constraint surface), `constraint_info()` every
constraint with its default level and weight; change one through a constraint
selection (see `optimaru.order_picking.constraints`).

Quick start::

    import optimaru.order_picking as op

    solution = op.generate_demo_data()       # the demo warehouse
    solution = op.solve(solution, time_limit_seconds=5.0, random_seed=0)
    print(solution.score, solution.routes())

pydantic request/response models (JSON in/out) live in
`optimaru.order_picking.models`.
"""

from .. import _api
from .._config import grouped as _grouped
from .._solve import solve_in_place, solver_config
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
from .models import disruption, solve_request, with_initial_solution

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


@_api.compiled_solve
def solve(
    solution: OrderPickingSolution,
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best=None,
    config: SolverConfig | None = None,
    constraints=None,
) -> OrderPickingSolution:
    """Solve an `OrderPickingSolution` in place and return it.

    ``config`` (a `SolverConfig`) is the base configuration; the explicit
    keyword arguments override it. ``stop_at_first_feasible`` terminates as
    soon as hard 0 is reached (``stop.target_score = (0, -inf)``). The default time
    budget is the engine's 30s.

    ``full_assert`` re-verifies every incremental score against a full recompute
    (a debugging aid; much slower).

    ``constraints`` picks the cost function (see `optimaru.order_picking.constraints`).
    Only the constraints in the list are scored, a name picked several times
    once per pick; None keeps all four defaults::

        from optimaru.order_picking.constraints import get_constraints
        op.solve(solution, constraints=get_constraints())
    """
    if not isinstance(solution, OrderPickingSolution):
        raise TypeError(
            f"solution must be an instance of OrderPickingSolution: {type(solution)!r} (models.solve_request solves a models.OrderPickingRequest)"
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
