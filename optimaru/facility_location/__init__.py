"""Facility location: assign every consumer to one facility, and pay for the facilities in use and the distances.

The decision is `Consumer.facility`, an index into `problem.facilities` (-1 = unassigned). At the default
weights::

  hard = -(demand above the capacity of each used facility)
  soft = -(2 x setup cost of the used facilities
           + 6 x distance to the facility (m) x distance_weight)

Weights come from the constraints of a solve (`optimaru.facility_location.constraints`); `constraint_info()`
lists them with their defaults.

Usage::

    import optimaru.facility_location as fl

    problem = fl.FacilityLocationProblem(facilities, consumers)
    fl.solve(problem, time_limit_seconds=5.0, random_seed=42)
    print(problem.score, problem.total_cost(), problem.total_distance_meters())

The JSON contract is `optimaru.facility_location.models` (pydantic).
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    ConstraintInfo,
    Consumer,
    Facility,
    FacilityLocationProblem,
    Location,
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
from .models import FacilityLocationProblemModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "ConstraintInfo",
    "Consumer",
    "Facility",
    "FacilityLocationProblem",
    "Location",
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


@_api.model_solve("facility-location", FacilityLocationProblemModel)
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

    A `FacilityLocationProblem` is solved in place; a `models.FacilityLocationProblemModel` is not changed: a
    new solved model comes back. The score is ``.score`` (``.hard``, ``.soft``) of the result.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``full_assert`` checks every incremental score
    against a full recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.facility_location.constraints`), None = the defaults::

        from optimaru.facility_location.constraints import get_constraints
        fl.solve(problem, constraints=get_constraints())

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`: a `distance_weight` other than 1 needs `distance_from_facility_cost`); an engine
    object is solved as it is.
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
    if isinstance(problem, FacilityLocationProblem):
        solve_in_place(Solver(cfg), problem, constraints)
        return problem
    if isinstance(problem, FacilityLocationProblemModel):
        core = problem.to_core()
        constraints = check_parameters(
            _parameter_uses(problem),
            constraints,
            _get_constraints,
            lambda picks: constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(problem, plan),
        )
        solve_in_place(Solver(cfg), core, constraints)
        return FacilityLocationProblemModel.from_core(core)
    raise TypeError(
        f"problem must be a FacilityLocationProblem or a models.FacilityLocationProblemModel: {type(problem)!r}"
    )
