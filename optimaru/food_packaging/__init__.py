"""Food packaging: assign packaging jobs to production lines, in order, with cleaning between products and one
operator per line.

The decision is `Line.jobs`, an ordered list of jobs per line. A job in no list is unassigned. The times of a
job follow from its place::

    startCleaning(first job)  = line.start          # no cleaning before the first job
    startCleaning(otherwise)  = end of the previous job
    startProduction           = startCleaning + cleanup(previous product -> product)
    end                       = startProduction + duration

The second decision, the operator of each line (`Line.operator_index`), is reassigned by hill climbing after
each search of the job lists. With at least as many operators as lines each line has its own and there is
nothing to reassign.

Times are int64 minutes from a shared origin (the demo instance: Monday 00:00 = 0);
`optimaru.food_packaging.models` converts them from and to `datetime.datetime`.

At the default weights::

    hard   = -(minutes past max_end_time + overlapping cleaning minutes of lines sharing an operator)
    medium = -(minutes past ideal_end_time + duration minutes of unassigned jobs)
    soft   = -(sum over the lines of (end of the last job - line start)^2)

The engine folds medium into soft at 10^10 per unit, which keeps the order of the levels while |soft| < 10^10
and |medium| < 9 * 10^5. No constraint reads `min_start_minute` and `priority`. `constraint_info()` lists the
constraints with their default levels and weights.

Usage::

    import optimaru.food_packaging as fp

    schedule = fp.generate_demo_data()
    fp.solve(schedule, time_limit_seconds=10.0, random_seed=42)
    print(schedule.score, schedule.score.is_feasible())
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    ConstraintInfo,
    Job,
    Line,
    Operator,
    PackagingSchedule,
    Product,
    Score,
    Solver,
    SolverConfig,
    assign_missing_operators,
    calculate_score,
    constraint_costs,
    constraint_info,
    explain_placements,
    generate_demo_data,
    improve_operator_assignment,
    list_constraints,
    recommend_placements,
)
from .constraints import get_constraints as _get_constraints
from .models import PackagingScheduleModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "ConstraintInfo",
    "Job",
    "Line",
    "Operator",
    "PackagingSchedule",
    "Product",
    "Score",
    "Solver",
    "SolverConfig",
    "assign_missing_operators",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "disruption",
    "explain_placements",
    "generate_demo_data",
    "improve_operator_assignment",
    "list_constraints",
    "recommend_placements",
    "solve",
    "solve_request",
    "with_initial_solution",
]


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("food-packaging", PackagingScheduleModel)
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

    A `PackagingSchedule` is solved in place; a `models.PackagingScheduleModel` is not changed: a new solved
    model comes back.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``full_assert`` checks every incremental score
    against a full recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.food_packaging.constraints`), None = the defaults::

        from optimaru.food_packaging.constraints import UnassignedJobsCost, get_constraints
        fp.solve(schedule, constraints=get_constraints())
        # unassigned minutes as soft instead of medium:
        others = [spec for spec in get_constraints() if spec.name != "unassigned_jobs_cost"]
        fp.solve(schedule, constraints=[*others, UnassignedJobsCost(level="soft")])

    The score reports each term on the level the selection gave it.

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`, which finds none in this use case).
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
    if isinstance(schedule, PackagingSchedule):
        solve_in_place(Solver(cfg), schedule, constraints)
        return schedule
    if isinstance(schedule, PackagingScheduleModel):
        core = schedule.to_core()
        constraints = check_parameters(
            _parameter_uses(schedule),
            constraints,
            _get_constraints,
            lambda picks: constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(schedule, plan),
        )
        solve_in_place(Solver(cfg), core, constraints)
        return PackagingScheduleModel.from_core(core)
    raise TypeError(f"schedule must be a PackagingSchedule or a models.PackagingScheduleModel: {type(schedule)!r}")
