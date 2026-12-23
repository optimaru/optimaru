"""Vehicle routing — C++ core with Python helpers.

`Location`, `Visit`, `Vehicle`, `Break`, `VehicleRoutePlan`, `Score`, `Solver`,
`SolverConfig`, `AcceptorType`, `OperatorSelectionType` and `calculate_score`
come from the compiled C++ core (`_core`). Each vehicle's ordered
`visit_indices` list (its route) is the decision; a visit
missing from every route is unassigned (penalized on the medium score level)
and ends up in `plan.unassigned_visit_indices` after solving. `solve(plan, ...)`
solves a plan in place and returns it; `solve_request` does the same for a
`models` request.

The solver is the shared engine in `core/optimaru/`: a cheapest-insertion construction
heuristic, then local search over relocate / swap / 2-opt / or-opt / tail-swap
moves, interleaved with adaptive ruin & recreate (ALNS) — random, related,
worst, SISR substring and whole-route ruins under an adaptive operator
selection scheme, repaired by regret-k insertion. Every ALNS knob is on
`SolverConfig`. Destroy-and-repair runs as an acceptor-judged move by default;
the unconditional stagnation kick is off (`perturbation.enabled = True` turns it on —
on a tightly loaded fleet it stalls the search, see `Solver::Config`). Two more
strategies run by default on top of the move mix: an ejection chain
(`strategies.ejection_chain_weight`) for the slack shifts a tightly loaded fleet needs,
and an iterated local search (`strategies.iterated_local_search_weight`: ruin a few
visits, repair, descend to a local optimum) that does most of the work on
large instances; with it the nearby neighbourhood is 25 visits
(`selection.driving_time_nearby_size`). See `Solver::Config` for the measurements behind
each default.

Score convention (hard / medium / soft), at the default weights:

* **hard** — capacity excess (`vehicle_capacity_cost`, `vehicle_capacities_cost`) +
  time-window lateness (`max_end_time_cost`) + late breaks (`vehicle_break_cost`), plus
  the optional route policies
  (`max_travel_time_cost`, `max_route_duration_cost`,
  `vehicle_max_end_time_cost`, `max_stops_cost`, `max_route_radius_cost`).
  0 = feasible.
* **medium** — -(penalty minutes of unassigned visits)
  (`unassigned_visits_cost`); the engine folds it into soft as
  ``medium * 10^9``.
* **soft** — -(total driving seconds) (`travel_time_cost`), plus
  `min_capacity_utilization_cost`, `vehicle_fixed_cost` and the opt-in
  weight-0 objectives.

Visits that share a `group` (`Visit.group_index`, `VisitModel.group`) are one job:
they ride one vehicle together or all stay unassigned (`visit_group_cost`, hard),
and `after` (`Visit.after_visit_indices`) puts a partial order on them
(`visit_order_cost`, hard). A group operator moves a group between vehicles as one
unit (`ruin_recreate.group_ruin`). A visit's load may be picked up at an earlier visit
of its group (`Visit.pickup_visit_index`, `VisitModel.picked_up_at`) instead of at the
depot: a pickup-and-delivery order is two such visits, and the capacity costs then hold
the most a route carries at any one point. A backhaul visit (`Visit.backhaul`,
`VisitModel.backhaul`) collects a load and carries it to the end of its trip; on a
rear-loaded vehicle (`Vehicle.backhauls_last`) every backhaul of a trip comes after its
deliveries (`backhaul_order_cost`, hard).

A visit may have several time windows (`Visit.time_windows`; `max_end_time_cost`
measures lateness against the last), a vehicle extra capacity dimensions such as
weight and volume (`Vehicle.capacities` against `Visit.demands`;
`vehicle_capacities_cost`, hard) and driver breaks (`Vehicle.breaks`, taken inside
their windows where the route allows; `vehicle_break_cost`, hard, for one that starts
late).

A vehicle's profile may list visits it may not serve (`ProfileVisits`,
`TravelProfile.forbidden_visits`; `profile_forbidden_visit_cost`, hard and always on)
and visits it is preferred for (`TravelProfile.preferred_visits`;
`profile_preferred_visit_cost`, soft).

Compared lexicographically: hard dominates medium dominates soft.
`constraint_info()` lists every constraint with its default level and weight;
`optimaru.vehicle_routing.constraints` picks and re-weights them.
"""

from .. import _api
from .._config import grouped as _grouped
from .._models import solve_as_request as _solve_as_request
from .._placements import unplaced_reasons as _unplaced_reasons
from .._solve import solve_in_place, solver_config
from ._core import (
    AcceptorType,
    Break,
    ConstraintInfo,
    Location,
    OperatorSelectionType,
    ProfileVisits,
    Score,
    Solver,
    SolverConfig,
    Vehicle,
    VehicleRoutePlan,
    Visit,
    calculate_score,
    constraint_costs,
    constraint_info,
    explain_placements,
    list_constraints,
    recommend_placements,
)
from .models import (
    RoutePlanRequest,
    RouteSolution,
    RoutingInput,
    disruption,
    explain_request,
    recommend_request,
    solve_request,
    with_initial_solution,
)

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

# Why each unassigned one is left out (optimaru._placements), read from explain_placements.
unassigned_reasons = _unplaced_reasons(
    explain_placements,
    lambda plan: sum(len(vehicle.visit_indices) for vehicle in plan.vehicles) == len(plan.visits),
    __name__,
    "visits",
)

__all__ = [
    "AcceptorType",
    "Break",
    "ConstraintInfo",
    "Location",
    "OperatorSelectionType",
    "ProfileVisits",
    "Score",
    "Solver",
    "SolverConfig",
    "Vehicle",
    "VehicleRoutePlan",
    "Visit",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "disruption",
    "explain_placements",
    "explain_request",
    "list_constraints",
    "recommend_placements",
    "recommend_request",
    "solve",
    "solve_request",
    "unassigned_reasons",
    "with_initial_solution",
]


def _solve_model(problem, **keywords):
    """`solve` for the problem model: the request these keywords describe, through `solve_request`."""
    return _solve_as_request(
        solve_request, lambda model, fields: RoutePlanRequest(model_input=model, **fields), problem, **keywords
    )


@_api.compiled_solve(RoutingInput, _solve_model)
def solve(
    plan: "VehicleRoutePlan | RoutingInput",
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best=None,
    config: SolverConfig | None = None,
    constraints=None,
) -> "VehicleRoutePlan | RouteSolution":
    """High-level API that solves `plan` in place and returns it.

    `plan` may also be the problem as a pydantic model, a `models.RoutingInput`: it is solved as
    `solve_request` solves the request these keywords describe, and the solution comes back
    as a new `models.RouteSolution`; the model is not changed. ``config`` then travels as the
    settings that differ from the defaults, and ``on_new_best`` is refused (a request has
    no callback). With an optimaru API key set, a model is solved on the API.

    ``config`` becomes the base settings (`SolverConfig`; None = engine defaults,
    a 30 s budget). Explicit keyword arguments override config.
    ``stop_at_first_feasible`` stops as soon as hard 0 is reached, ``full_assert``
    re-verifies every incremental score against a full recompute (a debugging aid,
    much slower), and ``on_new_best(step, score)`` is called on every new best.

    ``constraints`` picks the cost function directly (see
    `optimaru.vehicle_routing.constraints`). Only the listed constraints are scored;
    None uses the default constraints at their default weights::

        from optimaru.vehicle_routing.constraints import get_constraints
        vrp.solve(plan, constraints=get_constraints())

    With ``constraints`` None every plan is scored on the whole default set, the vehicle
    limits (`max_stops`, `max_travel_time`, `max_route_duration`, `min_load_ratio`,
    `fixed_cost`, `max_route_radius_meters`, `max_end_time`), visit groups, profile visit
    lists, several time windows, breaks, capacity dimensions, reload stops and backhauls
    included. ``parallel_solver_count`` applies with and without ``constraints``: every
    start scores on its own copy of the constraints.

    A list passed as ``constraints`` is used as it is, with one exception:
    `profile_forbidden_visit_cost` is scored on a plan with forbidden visits whether the list
    holds it or not, and a plan with preferred visits needs `profile_preferred_visit_cost` in
    the list (ValueError otherwise).

    The score is on the result: ``plan.score``. `solve_request` is the same solve for
    a `models` request (JSON in, JSON out). A visit the solve leaves unassigned costs medium
    points and raises nothing: `unassigned_reasons(plan)` names the rules in its way.

    Two vehicles or two visits with one id are refused (ValueError): results are read by id.
    """
    if not isinstance(plan, VehicleRoutePlan):
        raise TypeError(
            f"plan must be a VehicleRoutePlan or a models.RoutingInput: {type(plan)!r} (models.solve_request solves a models.RoutePlanRequest)"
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
