"""Task assigning: give tasks to employees, in the order each employee does them, so that everyone has the skills
and the work ends early.

The decision is `Employee.tasks`, the ordered list of task indices of an employee, done back to back. A task in
no list is unassigned. `calculate_score` and a solve set the derived fields::

    task.employee    the employee whose list has the task (-1 = unassigned)
    task.start_time  min_start_time for the first task, then max(end of the previous task, min_start_time)
    duration         base_duration x affinity multiplier (HIGH 1 / MEDIUM 2 / LOW 3 / NONE 4)

The score has four levels, compared from left to right. At the default weights::

    hard   missing skills
    soft0  unassigned tasks (the medium level)
    soft1  squared end time per employee
    soft2  end times of the tasks x 4 (critical) / x 2 (major) / x 1 (minor)

The engine has two: ``engine.hard = hard * 10**9 + soft0`` and ``engine.soft = soft1 * 10**7 + soft2``.
`constraint_info()` lists the constraints with their default levels and weights.

Usage::

    import optimaru.task_assigning as ta
    from optimaru.task_assigning.demo import generate_demo_data

    solution = generate_demo_data()      # models.TaskAssigningSolutionModel
    result = ta.solve(solution, time_limit_seconds=10.0, random_seed=42)
    print(result.score_hard, result.score_soft0, result.score_soft1, result.score_soft2)
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    Affinity,
    ConstraintInfo,
    Customer,
    Employee,
    Priority,
    Score,
    Solver,
    SolverConfig,
    Task,
    TaskAssigningSolution,
    TaskType,
    calculate_score,
    constraint_costs,
    constraint_info,
    explain_placements,
    list_constraints,
    recommend_placements,
)
from .constraints import get_constraints as _get_constraints
from .models import TaskAssigningSolutionModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "Affinity",
    "ConstraintInfo",
    "Customer",
    "Employee",
    "Priority",
    "Score",
    "Solver",
    "SolverConfig",
    "Task",
    "TaskAssigningSolution",
    "TaskType",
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
    # Stop at hard 0 with every task assigned: -(2**63) on soft1 and soft2 means no floor there.
    return solver_config(SolverConfig, first_feasible_limit=(0, 0, -(2**63), -(2**63)), **settings)


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("task-assigning", TaskAssigningSolutionModel)
def solve(
    solution: _Problem,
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
    """Solve `solution` and return it solved.

    A `_core.TaskAssigningSolution` is solved in place; a `models.TaskAssigningSolutionModel` is not changed: a
    new solved model comes back. The score is ``.score`` (``.hard``, ``.soft0``, ``.soft1``, ``.soft2``) of the
    engine object, ``score_hard`` ... ``score_soft2`` of the model.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0 and every task is assigned. ``on_new_best(step,
    score)`` is called on every new best solution. ``full_assert`` checks every incremental score against a full
    recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.task_assigning.constraints`), None = the defaults::

        from optimaru.task_assigning.constraints import get_constraints
        ta.solve(solution, constraints=get_constraints())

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
    if isinstance(solution, TaskAssigningSolution):
        solve_in_place(Solver(cfg), solution, constraints)
        return solution
    if not isinstance(solution, TaskAssigningSolutionModel):
        raise TypeError(
            f"solution must be a TaskAssigningSolution or a models.TaskAssigningSolutionModel: {type(solution)!r}"
        )
    core_solution = solution.to_core()
    constraints = check_parameters(
        _parameter_uses(solution),
        constraints,
        _get_constraints,
        lambda picks: constraint_costs(core_solution, picks),
        reference=lambda plan: _disruption_reference(solution, plan),
    )
    solve_in_place(Solver(cfg), core_solution, constraints)
    return TaskAssigningSolutionModel.from_core(core_solution)
