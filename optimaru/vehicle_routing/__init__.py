"""Vehicle routing: assign the visits to vehicles and order each route, with time windows, capacities, breaks and
visit groups.

The decision is each vehicle's `visit_indices`, its route in order. A visit in no route is unassigned: it costs
medium points and is listed in `plan.unassigned_visit_indices` after a solve. At the default weights::

  hard   = -(capacity excess + time-window lateness + late breaks + excess over the vehicle limits
             + 1000 * (split groups + broken visit orders + misplaced backhauls + forbidden visits))
  medium = -(penalty minutes of the unassigned visits)
  soft   = -(driving seconds + missing minimum load + vehicle fixed costs
             + 600 * preferred visits on another vehicle)

Hard comes before medium, medium before soft (the engine folds medium into soft as ``medium * 10^9``).
`constraint_info()` lists every constraint with its level and weight; `optimaru.vehicle_routing.constraints`
picks and re-weights them.

Usage::

    import optimaru.vehicle_routing as vrp
    from optimaru.vehicle_routing.models import RoutingInput

    problem = RoutingInput.model_validate(data)
    solution = vrp.solve(problem, time_limit_seconds=5.0)   # a models.RouteSolution

`solve` also solves an engine object (`VehicleRoutePlan`) in place, and `solve_request` a
`models.RoutePlanRequest`. The search is a cheapest insertion, then local search with ruin and recreate; its
settings are on `SolverConfig`.

What a problem may hold beside a vehicle's capacity and a visit's time window (engine object, model field where
the name differs):

- Groups (`Visit.group_index`, `VisitModel.group`): the visits ride one vehicle or all stay unassigned.
  `Visit.after_visit_indices` (`after`) orders them.
- Pickups (`Visit.pickup_visit_index`, `picked_up_at`): the load comes from an earlier visit of the group
  instead of the depot. The capacity costs then count the most a route carries at any one point.
- Backhauls (`Visit.backhaul`): a load collected and carried to the end of the trip, after the deliveries on a
  vehicle with `backhauls_last`.
- Reload stops (`Visit.reload`): the vehicle loads again, so a route makes several trips.
- Several time windows (`Visit.time_windows`), extra capacity dimensions (`Vehicle.capacities` against
  `Visit.demands`) and driver breaks (`Vehicle.breaks`).
- Profiles (`TravelProfile`): driving times and distances, the visits a vehicle may not serve and those it is
  preferred for.
"""

from typing import Unpack, overload

from .. import _api
from .._config import grouped as _grouped
from .._models import solve_as_request as _solve_as_request
from .._placements import unplaced_reasons as _unplaced_reasons
from .._solve import FIRST_FEASIBLE_LIMIT_WITH_MEDIUM, SolveKeywords, solve_in_place, solver_config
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


@overload
def solve(plan: VehicleRoutePlan, **keywords: Unpack[SolveKeywords[SolverConfig]]) -> VehicleRoutePlan: ...
@overload
def solve(plan: RoutingInput, **keywords: Unpack[SolveKeywords[SolverConfig]]) -> RouteSolution: ...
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
    """Solve `plan` in place and return it.

    `plan` may also be a `models.RoutingInput`: it is not changed, and a new `models.RouteSolution` comes back,
    as from `solve_request`. ``config`` then travels as the settings that differ from the defaults, and
    ``on_new_best`` is refused. With an optimaru API key set, a model is solved on the API.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``on_new_best(step, score)`` is called on every new
    best solution. ``full_assert`` checks every incremental score against a full recompute (debugging, much
    slower).

    ``constraints`` is the cost function (see `optimaru.vehicle_routing.constraints`), None = the defaults::

        from optimaru.vehicle_routing.constraints import get_constraints
        vrp.solve(plan, constraints=get_constraints())

    A list is used as given, with one exception: `profile_forbidden_visit_cost` is always scored on a plan with
    forbidden visits. A plan with preferred visits needs `profile_preferred_visit_cost` in the list (ValueError
    otherwise).

    The score is ``plan.score``. `unassigned_reasons(plan)` names the constraints that keep a visit unassigned.
    Two vehicles or two visits with one id are refused (ValueError).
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
        first_feasible_limit=FIRST_FEASIBLE_LIMIT_WITH_MEDIUM,
    )
    solve_in_place(Solver(cfg), plan, constraints)
    return plan
