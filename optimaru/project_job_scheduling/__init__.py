"""Project job scheduling (multi-project RCPSP) — Python wrapper of the C++
solver on the optimaru engine.

`Project`/`Resource`/`ResourceRequirement`/`ExecutionMode`/`Job`/`Allocation`/
`ProjectJobSchedule`/`JobType`/`Score`/`Solver`/`SolverConfig` and
`calculate_score` come from the compiled C++ core (`_core`).

The two decisions per allocation (execution mode, delay∈[0, 500)) are one
composite-encoded assignment-shape variable `Allocation.mode_delay`::

    -1                                  uninitialized (no resource use;
                                        dates pass through with delay 0/duration 0)
    delay * max_mode_count + mode_slot  (real mode index = mode_slot %
                                        the job's mode count)

The dates (predecessors done → start → end) are derived state: `calculate_score` /
`Solver.solve` recompute them in topological order and fill
`Allocation.start_date`/`end_date`. SOURCE/SINK allocations are always pinned, and if
uninitialized before solving they are fixed to (first mode, delay 0).

Score convention (hard / medium / soft levels), at the default weights:
  hard   1. non_renewable_resource_capacity_cost  use per non-renewable resource above
                                                  capacity, over the whole horizon
  hard   2. renewable_resource_capacity_cost      use per renewable resource x day above
                                                  capacity
  medium 3. project_delay_cost                    per-project delay (sink end - critical
                                                  path end, positive only), in days
  soft   4. makespan_cost                         the latest sink end date
(0 hard == feasible). Lexicographic comparison (hard first). Internally it maps onto
Score(int64, double) with the domain's medium fold
`engine.soft = medium * 10**9 + soft` (level order preserved).

The constraints and their defaults (level, weight in units of that level) live in the C++
components; `constraint_info()` reports them, `list_constraints()` lists the names and
`constraint_costs()` gives the raw per-constraint costs of a schedule::

    {row.name: (row.default_level, row.default_weight) for row in pjs.constraint_info()}
    # {'non_renewable_resource_capacity_cost': ('hard', 1.0), ...,
    #  'project_delay_cost': ('medium', 1.0), 'makespan_cost': ('soft', 1.0)}

The high-level entry point is `solve`::

    import optimaru.project_job_scheduling as pj
    from optimaru.project_job_scheduling.demo import generate_demo_data

    schedule = generate_demo_data()                 # models.ProjectJobScheduleModel
    result = pj.solve(schedule, time_limit_seconds=10.0, random_seed=42)
    print(result.score_hard, result.score_medium, result.score_soft)

The pydantic mirror (for serialization) is in `optimaru.project_job_scheduling.models`.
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
    # Stop as soon as hard 0 is reached: -(2**63) on medium/soft is "no floor", so the
    # engine compares hard only and no soft total, however low, misses the stop.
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
    """High-level API that solves a project job scheduling problem and returns it in the same shape.

    ``schedule`` is a `_core.ProjectJobSchedule` (solved in place and
    returned) or a `models.ProjectJobScheduleModel` (converted to the engine shape,
    solved, and returned as a new model, the one passed in left as it was).

    ``config`` becomes the base settings (`SolverConfig`; None = engine default
    30 s budget). Explicit keyword arguments override config.
    ``stop_at_first_feasible`` stops as soon as hard 0 is reached.
    ``on_new_best`` is called with ``(step, Score)`` on every new best.

    ``constraints`` picks the cost function directly
    (see `optimaru.project_job_scheduling.constraints`). Only the listed constraints are scored; None
    uses all four default constraints::

        from optimaru.project_job_scheduling.constraints import ProjectDelayCost, get_constraints
        pjs.solve(schedule, constraints=get_constraints())
        # project delay as soft days instead of medium:
        others = [spec for spec in get_constraints() if spec.name != "project_delay_cost"]
        pjs.solve(schedule, constraints=[*others, ProjectDelayCost(level="soft")])

    The result's score then reports each term on the level the selection gave it.

    A model that sets a parameter whose costs the constraints leave out is refused with
    ValueError (`models.parameter_uses`): the solve would not score it. A compiled schedule is
    not checked.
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
