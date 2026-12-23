"""Pickup and delivery with time windows (PDPTW) — C++ core, Python bindings.

A transport **request** is a pickup and a dropoff that one vehicle must serve,
pickup first, without ever exceeding its capacity in between. That coupling is
the whole difference from `optimaru.vehicle_routing`: a plain visit can be moved anywhere,
a PDP stop drags its partner along.

The solution is `PdpRoutePlan`: each vehicle's ordered `node_indices` (its
route) is the decision, and a stop in no route is unassigned (it lands
in `plan.unassigned_node_indices`).

Score (hard / medium / soft, lexicographic), at the default weights:

* **hard** — capacity peak along the route (`vehicle_capacity_cost`), time-window
  lateness (`max_end_time_cost`), and the coupling constraints (`paired_request_cost`,
  `same_vehicle_cost`, `pickup_before_dropoff_cost`: a request is routed whole or
  not at all, on one vehicle, pickup before dropoff). 0 = feasible.
* **medium** — service minutes of the requests left unrouted (1 per request at least)
  (`unassigned_requests_cost`); the engine folds it into soft as ``medium * 10^9``.
* **soft** — total driving seconds (`travel_time_cost`).

`constraint_info()` lists every constraint with its default level and weight;
`optimaru.pickup_delivery.constraints` picks and re-weights them.

The solver is the shared engine in `core/optimaru/`, with operators
registered on top of it whose unit is the request, not the stop. The request
moves take requests out of their routes and put each back, pickup and dropoff
together, at its cheapest feasible slot pair (`ruin_recreate.request_ruin`), or carry
a bundle of requests from one route to another and swap bundles between routes
(`custom_moves.bundle`). A pair move repairs requests whose pair is broken
(`custom_moves.pair`) and a pair ruin kicks whole requests, never half of one
(`ruin_recreate.pair_ruin`). All are on by default; the switches turn them off to measure
what they are worth.

Requests that share a `group` (`Delivery.group_index`, `DeliveryModel.group`) are
one job: they ride one vehicle together or all stay unassigned
(`request_group_cost`), and the request moves carry them as one unit.

A vehicle's profile may list requests it may not carry (`ProfileRequests`,
`TravelProfile.forbidden_requests`; `profile_forbidden_request_cost`, hard and always
on) and requests it is preferred for (`TravelProfile.preferred_requests`;
`profile_preferred_request_cost`, soft).
"""

from .. import _api
from .._config import grouped as _grouped
from .._models import solve_as_request as _solve_as_request
from .._placements import unplaced_reasons as _unplaced_reasons
from .._solve import solve_in_place, solver_config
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
from .constraints import get_constraints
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
    """High-level API that solves `plan` in place and returns it.

    `plan` may also be the problem as a pydantic model, a `models.PdpInput`: it is solved as
    `solve_request` solves the request these keywords describe, and the solution comes back
    as a new `models.PdpSolution`; the model is not changed. ``config`` then travels as the
    settings that differ from the defaults, and ``on_new_best`` is refused (a request has
    no callback). With an optimaru API key set, a model is solved on the API.

    ``config`` becomes the base settings (`SolverConfig`; None = engine defaults,
    a 30 s budget). Explicit keyword arguments override config.
    ``stop_at_first_feasible`` stops as soon as hard 0 is reached, ``full_assert``
    re-verifies every incremental score against a full recompute (a debugging aid,
    much slower), and ``on_new_best(step, score)`` is called on every new best.

    ``constraints`` picks the cost function directly (see
    `optimaru.pickup_delivery.constraints`). Only the listed constraints are scored;
    None uses the default constraints at their default weights::

        from optimaru.pickup_delivery.constraints import get_constraints
        pdp.solve(plan, constraints=get_constraints())

    The default constraints include the vehicle limits, pinned stops, required vehicles,
    request groups and profile request lists of the plan; `Solver(config).solve(plan)` and
    `calculate_score(plan)` score on them too. A list passed as ``constraints`` is used as
    it is, with one exception:
    `profile_forbidden_request_cost` is scored on a plan with forbidden requests whether the
    list holds it or not, and a plan with preferred requests needs
    `profile_preferred_request_cost` in the list (ValueError otherwise).
    With ``parallel_solver_count`` above 1 each start scores on its own copy of the
    constraints.

    The score is on the result: ``plan.score``. `solve_request` is the same solve for
    a `models` request (JSON in, JSON out). A request the solve leaves unassigned costs medium
    points and raises nothing: `unassigned_reasons(plan)` names the rules in its way.

    Two vehicles, two requests or two stops with one id are refused (ValueError): results are read by id.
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
        # Hard 0: -(2**63) on medium/soft is "no floor" (the engine compares hard only).
        first_feasible_limit=(0, -(2**63), -(2**63)),
    )
    solve_in_place(Solver(cfg), plan, constraints)
    return plan
