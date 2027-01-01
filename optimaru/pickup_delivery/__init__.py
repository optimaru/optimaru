"""Pickup and delivery with time windows (PDPTW): a request is a pickup and a dropoff that one vehicle serves,
pickup first, within its capacity all along the route.

The decision is each vehicle's `node_indices`, its route in order (a node is one stop). A stop in no route is
unassigned and is listed in `plan.unassigned_node_indices` after a solve. At the default weights::

  hard   = -(load excess + time-window lateness + excess over the vehicle limits
             + 1000 * (requests half routed, split over vehicles or dropped off before the pickup
                       + split groups + requests off their required vehicle + stops of forbidden requests)
             + 1e12 * displaced pinned stops)
  medium = -(service minutes of the unassigned requests, at least 1 each)
  soft   = -(driving seconds + missing minimum load + vehicle fixed costs
             + 300 * stops of preferred requests on another vehicle)

Hard comes before medium, medium before soft (the engine folds medium into soft as ``medium * 10^9``).
`constraint_info()` lists every constraint with its level and weight; `optimaru.pickup_delivery.constraints`
picks and re-weights them.

Usage::

    import optimaru.pickup_delivery as pdp
    from optimaru.pickup_delivery.models import PdpInput

    problem = PdpInput.model_validate(data)
    solution = pdp.solve(problem, time_limit_seconds=5.0)   # a models.PdpSolution

`solve` also solves an engine object (`PdpRoutePlan`) in place, and `solve_request` a `models.PdpRequest`.

The search moves whole requests: it takes some out and puts each back at its cheapest pair of slots
(`ruin_recreate.request_ruin`), moves or swaps bundles of requests between routes (`custom_moves.bundle`),
repairs broken pairs (`custom_moves.pair`) and ruins whole requests in a kick (`ruin_recreate.pair_ruin`). All
are on by default.

Requests with the same `group` (`Delivery.group_index`, `DeliveryModel.group`) ride one vehicle together or all
stay unassigned (`request_group_cost`). A vehicle's profile (`TravelProfile`) may list requests it may not carry
(`profile_forbidden_request_cost`, always on) and requests it is preferred for
(`profile_preferred_request_cost`).
"""

from typing import Unpack, overload

from .. import _api
from .._config import grouped as _grouped
from .._models import solve_as_request as _solve_as_request
from .._placements import unplaced_reasons as _unplaced_reasons
from .._solve import FIRST_FEASIBLE_LIMIT_WITH_MEDIUM, SolveKeywords, solve_in_place, solver_config
from ._core import (
    AcceptorType,
    ConstraintInfo,
    Delivery,
    Location,
    Node,
    OperatorSelectionType,
    PdpRoutePlan,
    ProfileRequests,
    Score,
    Solver,
    SolverConfig,
    Vehicle,
    build_random_instance,
    calculate_score,
    constraint_costs,
    constraint_info,
    explain_placements,
    list_constraints,
    recommend_placements,
)
from .models import PdpInput, PdpRequest, PdpSolution, disruption, solve_request, with_initial_solution

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

# Why each unassigned one is left out (optimaru._placements), read from explain_placements.
unassigned_reasons = _unplaced_reasons(
    explain_placements,
    lambda plan: sum(len(vehicle.node_indices) for vehicle in plan.vehicles) == len(plan.nodes),
    __name__,
    "requests",
)

__all__ = [
    "AcceptorType",
    "ConstraintInfo",
    "Delivery",
    "Location",
    "Node",
    "OperatorSelectionType",
    "PdpRoutePlan",
    "ProfileRequests",
    "Score",
    "Solver",
    "SolverConfig",
    "Vehicle",
    "build_random_instance",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "disruption",
    "explain_placements",
    "list_constraints",
    "recommend_placements",
    "solve",
    "solve_request",
    "unassigned_reasons",
    "with_initial_solution",
]


def _solve_model(problem, **keywords):
    """`solve` for the problem model: the request these keywords describe, through `solve_request`."""
    return _solve_as_request(
        solve_request, lambda model, fields: PdpRequest(model_input=model, **fields), problem, **keywords
    )


@overload
def solve(plan: PdpRoutePlan, **keywords: Unpack[SolveKeywords[SolverConfig]]) -> PdpRoutePlan: ...
@overload
def solve(plan: PdpInput, **keywords: Unpack[SolveKeywords[SolverConfig]]) -> PdpSolution: ...
@_api.compiled_solve(PdpInput, _solve_model)
def solve(
    plan: "PdpRoutePlan | PdpInput",
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best=None,
    config: SolverConfig | None = None,
    constraints=None,
) -> "PdpRoutePlan | PdpSolution":
    """Solve `plan` in place and return it.

    `plan` may also be a `models.PdpInput`: it is not changed, and a new `models.PdpSolution` comes back, as
    from `solve_request`. ``config`` then travels as the settings that differ from the defaults, and
    ``on_new_best`` is refused. With an optimaru API key set, a model is solved on the API.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``on_new_best(step, score)`` is called on every new
    best solution. ``full_assert`` checks every incremental score against a full recompute (debugging, much
    slower).

    ``constraints`` is the cost function (see `optimaru.pickup_delivery.constraints`), None = the defaults::

        from optimaru.pickup_delivery.constraints import get_constraints
        pdp.solve(plan, constraints=get_constraints())

    A list is used as given, with one exception: `profile_forbidden_request_cost` is always scored on a plan
    with forbidden requests. A plan with preferred requests needs `profile_preferred_request_cost` in the list
    (ValueError otherwise).

    The score is ``plan.score``. `unassigned_reasons(plan)` names the constraints that keep a request
    unassigned. Two vehicles, requests or stops with one id are refused (ValueError).
    """
    if not isinstance(plan, PdpRoutePlan):
        raise TypeError(
            f"plan must be a PdpRoutePlan or a models.PdpInput: {type(plan)!r} (models.solve_request solves a models.PdpRequest)"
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
        first_feasible_limit=FIRST_FEASIBLE_LIMIT_WITH_MEDIUM,
    )
    solve_in_place(Solver(cfg), plan, constraints)
    return plan
