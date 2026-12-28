"""Flight crew scheduling: pick a crew member for every crew seat of every flight.

The decision is `FlightAssignment.employee`, an employee index (-1 = unassigned). At the default weights::

  hard = -(100 * seats whose crew member lacks the required skill
           + 10 * pairs of one crew member's flights that overlap
           + broken connections (landing at another airport than the next departure)
           + 10 * seats of a crew member unavailable on a day of the flight)
  soft = -(1000 * first flights that do not leave from home
           + 1000 * last flights that do not land at home)

Weights come from the constraints of a solve (`optimaru.flight_crew_scheduling.constraints`);
`constraint_info()` lists them with their defaults.

Usage::

    import optimaru.flight_crew_scheduling as fcs
    from optimaru.flight_crew_scheduling.models import FlightCrewScheduleModel

    schedule = FlightCrewScheduleModel.model_validate(data)
    solved = fcs.solve(schedule, time_limit_seconds=10.0, random_seed=42)   # a new, solved model
    core = schedule.to_core(); fcs.solve(core)                              # or the engine object, in place
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    Airport,
    ConstraintInfo,
    Employee,
    Flight,
    FlightAssignment,
    FlightCrewSchedule,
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
from .models import FlightCrewScheduleModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "Airport",
    "ConstraintInfo",
    "Employee",
    "Flight",
    "FlightAssignment",
    "FlightCrewSchedule",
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


@_api.model_solve("flight-crew-scheduling", FlightCrewScheduleModel, dicts=True)
def solve(
    schedule: _Problem,
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best=None,
    config=None,
    constraints=None,
) -> _Problem:
    """Solve `schedule` and return it solved.

    A `FlightCrewSchedule` is solved in place; a `models.FlightCrewScheduleModel`, or a dict of that shape, is
    not changed: a new solved model comes back. The score is ``.score`` (``.hard``, ``.soft``) of the engine
    object, ``score_hard`` / ``score_soft`` of the model.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``full_assert`` checks every incremental score
    against a full recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.flight_crew_scheduling.constraints`), None = the
    defaults::

        from optimaru.flight_crew_scheduling.constraints import get_constraints
        solved = fcs.solve(schedule, constraints=get_constraints())

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`).
    """
    if config is not None and not isinstance(config, SolverConfig):
        if not hasattr(config, "to_core"):
            raise ValueError("config must be a SolverConfig or an object with to_core() (models.SolveConfig)")
        config = config.to_core()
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
    if isinstance(schedule, FlightCrewSchedule):
        solve_in_place(Solver(cfg), schedule, constraints)
        return schedule
    model = (
        schedule if isinstance(schedule, FlightCrewScheduleModel) else FlightCrewScheduleModel.model_validate(schedule)
    )
    core = model.to_core()
    constraints = check_parameters(
        _parameter_uses(model),
        constraints,
        _get_constraints,
        lambda picks: constraint_costs(core, picks),
        reference=lambda plan: _disruption_reference(model, plan),
    )
    solve_in_place(Solver(cfg), core, constraints)
    return FlightCrewScheduleModel.from_core(core)
