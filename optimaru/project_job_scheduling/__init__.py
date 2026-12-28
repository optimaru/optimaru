"""Project job scheduling (multi-project RCPSP): choose an execution mode and a start for every job, within the
capacities of the resources and the order of the jobs.

The decision is `Allocation.mode_delay`, the job's execution mode and its delay (0 to 499 days after its
predecessors are done) in one integer::

    -1                                  unassigned (uses no resource, takes no time)
    delay * max_mode_count + mode_slot  (mode index = mode_slot % the job's mode count)

The dates (predecessors done, start, end) follow from it: `calculate_score` and `Solver.solve` fill them in.
SOURCE and SINK allocations are always pinned; one that is unassigned is set to (first mode, delay 0) before a
solve.

At the default weights::

    hard   = -(use of non-renewable resources above capacity, over the whole horizon
               + use of renewable resources above capacity, per day)
    medium = -(days the projects end after their critical path)
    soft   = -(the day the last project ends)

The engine folds medium into soft at 10^9 per unit, which keeps the order of the levels. `constraint_info()`
lists the constraints with their default levels and weights.

Usage::

    import optimaru.project_job_scheduling as pj
    from optimaru.project_job_scheduling.demo import generate_demo_data

    schedule = generate_demo_data()                 # models.ProjectJobScheduleModel
    result = pj.solve(schedule, time_limit_seconds=10.0, random_seed=42)
    print(result.score_hard, result.score_medium, result.score_soft)
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    Allocation,
    ConstraintInfo,
    ExecutionMode,
    Job,
    JobType,
    Project,
    ProjectJobSchedule,
    Resource,
    ResourceRequirement,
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
from .models import ProjectJobScheduleModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "Allocation",
    "ConstraintInfo",
    "ExecutionMode",
    "Job",
    "JobType",
    "Project",
    "ProjectJobSchedule",
    "Resource",
    "ResourceRequirement",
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


def _build_config(**settings) -> SolverConfig:
    """`solve()`'s `config` and keyword overrides as the `SolverConfig` of the solve."""
    # -(2**63) on medium and soft means no floor: the solve stops at hard 0 whatever the other levels are.
    return solver_config(SolverConfig, first_feasible_limit=(0, -(2**63), -(2**63)), **settings)


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("project-job-scheduling", ProjectJobScheduleModel)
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

    A `ProjectJobSchedule` is solved in place; a `models.ProjectJobScheduleModel` is not changed: a new solved
    model comes back.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``on_new_best(step, score)`` is called on every new
    best solution.

    ``constraints`` is the cost function (see `optimaru.project_job_scheduling.constraints`), None = the
    defaults::

        from optimaru.project_job_scheduling.constraints import ProjectDelayCost, get_constraints
        pjs.solve(schedule, constraints=get_constraints())
        # project delay as soft days instead of medium:
        others = [spec for spec in get_constraints() if spec.name != "project_delay_cost"]
        pjs.solve(schedule, constraints=[*others, ProjectDelayCost(level="soft")])

    The score reports each term on the level the selection gave it.

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`).
    """
    cfg = _build_config(
        time_limit_seconds=time_limit_seconds,
        random_seed=random_seed,
        parallel_solver_count=parallel_solver_count,
        stop_at_first_feasible=stop_at_first_feasible,
        full_assert=full_assert,
        on_new_best=on_new_best,
        config=config,
    )
    if isinstance(schedule, ProjectJobSchedule):
        solve_in_place(Solver(cfg), schedule, constraints)
        return schedule
    if not isinstance(schedule, ProjectJobScheduleModel):
        raise TypeError(
            f"schedule must be a ProjectJobSchedule or a models.ProjectJobScheduleModel: {type(schedule)!r}"
        )
    core_schedule = schedule.to_core()
    constraints = check_parameters(
        _parameter_uses(schedule),
        constraints,
        _get_constraints,
        lambda picks: constraint_costs(core_schedule, picks),
        reference=lambda plan: _disruption_reference(schedule, plan),
    )
    solve_in_place(Solver(cfg), core_schedule, constraints)
    return ProjectJobScheduleModel.from_core(core_schedule)
