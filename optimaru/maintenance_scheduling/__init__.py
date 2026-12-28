"""Maintenance scheduling: give every maintenance job a crew and a start date on a weekday.

The decision is `Job.crew_date`, both choices in one integer::

    crew_date = start_date_index * crew_count + crew_index   (-1 = unassigned)

The engine objects hold dates as epoch days (days since 1970-01-01), the pydantic models
(`optimaru.maintenance_scheduling.models`) as `datetime.date`.

At the default weights::

    hard = -(days two jobs of one crew overlap + days started too early + days ended too late)
    soft = -(days ended before the ideal date + 1'000'000 x days ended after it
             + 1'000 x days two jobs overlap, per tag they share)

`constraint_info()` lists the constraints with their default levels and weights.

Usage::

    import optimaru.maintenance_scheduling as mnt

    schedule = mnt.generate_demo_data("SMALL")
    mnt.solve(schedule, time_limit_seconds=10.0, random_seed=42)
    print(schedule.score, schedule.score.is_feasible())
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    ConstraintInfo,
    Crew,
    Job,
    MaintenanceSchedule,
    Score,
    Solver,
    SolverConfig,
    calculate_score,
    constraint_costs,
    constraint_info,
    explain_placements,
    generate_demo_data,
    list_constraints,
    plus_business_days,
    recommend_placements,
)
from .constraints import get_constraints as _get_constraints
from .models import MaintenanceScheduleModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "ConstraintInfo",
    "Crew",
    "Job",
    "MaintenanceSchedule",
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
    "plus_business_days",
    "recommend_placements",
    "solve",
    "solve_request",
    "with_initial_solution",
]


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("maintenance-scheduling", MaintenanceScheduleModel)
def solve(
    schedule: _Problem,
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
    """Solve `schedule` and return it solved.

    A `MaintenanceSchedule` is solved in place; a `models.MaintenanceScheduleModel` is not changed: a new solved
    model comes back.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``full_assert`` checks every incremental score
    against a full recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.maintenance_scheduling.constraints`), None = the
    defaults::

        from optimaru.maintenance_scheduling.constraints import get_constraints
        mnt.solve(schedule, constraints=get_constraints())

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`). A compiled schedule is not checked.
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
    if isinstance(schedule, MaintenanceSchedule):
        solve_in_place(Solver(cfg), schedule, constraints)
        return schedule
    if isinstance(schedule, MaintenanceScheduleModel):
        core = schedule.to_core()
        constraints = check_parameters(
            _parameter_uses(schedule),
            constraints,
            _get_constraints,
            lambda picks: constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(schedule, plan),
        )
        solve_in_place(Solver(cfg), core, constraints)
        return MaintenanceScheduleModel.from_core(core)
    raise TypeError(f"schedule must be a MaintenanceSchedule or a models.MaintenanceScheduleModel: {type(schedule)!r}")
