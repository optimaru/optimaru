"""Employee scheduling: give every shift to an employee with the right skill, within working-time limits and close
to what people asked for.

The decision is `Shift.employee_index`, an employee's position in the list (-1 = unassigned). hard counts the
violations (0 = feasible), soft holds the preferences and the fairness.

Usage::

    import optimaru.employee_scheduling as es

    schedule = es.make_random_roster(days=5, employees=6)
    es.solve(schedule, time_limit_seconds=5.0, random_seed=42)
    print(es.summary(schedule))

The cost function is a list of constraint specs (`optimaru.employee_scheduling.constraints`);
`constraint_info()` lists all of them with their default level and weight. `optimaru.employee_scheduling.models`
holds the JSON request and solution models, `optimaru.employee_scheduling.demo.generate_demo_data` builds a
sample request, and `with_initial_solution` starts a solve from an earlier result.
"""

from typing import Unpack, overload

from .. import _api
from .._config import grouped as _grouped
from .._models import solve_as_request as _solve_as_request
from .._solve import SolveKeywords, solver_config
from ._core import (
    CONSTRAINT_NAMES,
    MAX_DAY,
    MINUTES_PER_DAY,
    ConstraintInfo,
    DecomposedCalculator,
    Employee,
    EmployeeSchedule,
    Score,
    Shift,
    Solver,
    SolverConfig,
    calculate_score,
    constraint_costs,
    constraint_info,
    default_calculator,
    explain_placements,
    minutes,
    recommend_placements,
)
from .constraints import (
    AssignmentCost,
    Constraint,
    DayPatternCost,
    DesiredDayCost,
    DesiredShiftCost,
    DisruptionCost,
    EmployeeUnavailabilityCost,
    LocationImbalanceCost,
    LocationRunGapCost,
    LocationRunLengthCost,
    MaxConsecutiveDaysCost,
    MaxConsecutiveDaysOffCost,
    MaxOneShiftPerDayCost,
    MaxWeeklyMinutesCost,
    MinConsecutiveDaysCost,
    MinRestCost,
    MinWeeklyMinutesCost,
    MinWeeklyRestDaysCost,
    RequiredSkillCost,
    RestAfterConsecutiveWorkCost,
    RestAfterLocationRunCost,
    ShiftCountGapCost,
    ShiftCountImbalanceCost,
    ShiftCoverageCost,
    ShiftOverlapCost,
    TargetDaysOffCost,
    UnassignedShiftsCost,
    UndesiredDayCost,
    WeeklyMinutesGapCost,
    WorkerDayCountInRangeCost,
    WorkerLocationCountCost,
    WorkerPairingCost,
    list_constraints,
)
from .demo import make_random_roster
from .models import (
    ScheduleRequest,
    ScheduleSolution,
    SchedulingInput,
    disruption,
    explain_request,
    recommend_request,
    solve_request,
    with_initial_solution,
)
from .report import summary, to_dataframe

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "CONSTRAINT_NAMES",
    "MAX_DAY",
    "MINUTES_PER_DAY",
    "AssignmentCost",
    "Constraint",
    "ConstraintInfo",
    "DayPatternCost",
    "DecomposedCalculator",
    "DesiredDayCost",
    "DesiredShiftCost",
    "DisruptionCost",
    "Employee",
    "EmployeeSchedule",
    "EmployeeUnavailabilityCost",
    "LocationImbalanceCost",
    "LocationRunGapCost",
    "LocationRunLengthCost",
    "MaxConsecutiveDaysCost",
    "MaxConsecutiveDaysOffCost",
    "MaxOneShiftPerDayCost",
    "MaxWeeklyMinutesCost",
    "MinConsecutiveDaysCost",
    "MinRestCost",
    "MinWeeklyMinutesCost",
    "MinWeeklyRestDaysCost",
    "RequiredSkillCost",
    "RestAfterConsecutiveWorkCost",
    "RestAfterLocationRunCost",
    "Score",
    "Shift",
    "ShiftCountGapCost",
    "ShiftCountImbalanceCost",
    "ShiftCoverageCost",
    "ShiftOverlapCost",
    "Solver",
    "SolverConfig",
    "TargetDaysOffCost",
    "UnassignedShiftsCost",
    "UndesiredDayCost",
    "WeeklyMinutesGapCost",
    "WorkerDayCountInRangeCost",
    "WorkerLocationCountCost",
    "WorkerPairingCost",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "default_calculator",
    "disruption",
    "explain_placements",
    "explain_request",
    "list_constraints",
    "make_random_roster",
    "minutes",
    "recommend_placements",
    "recommend_request",
    "solve",
    "solve_request",
    "summary",
    "to_dataframe",
    "with_initial_solution",
]


def _solve_model(problem, **keywords):
    """`solve` for the problem model: the request these keywords describe, through `solve_request`."""
    return _solve_as_request(
        solve_request, lambda model, fields: ScheduleRequest(model_input=model, **fields), problem, **keywords
    )


@overload
def solve(schedule: EmployeeSchedule, **keywords: Unpack[SolveKeywords[SolverConfig]]) -> EmployeeSchedule: ...
@overload
def solve(schedule: SchedulingInput, **keywords: Unpack[SolveKeywords[SolverConfig]]) -> ScheduleSolution: ...
@_api.compiled_solve(SchedulingInput, _solve_model)
def solve(
    schedule: "EmployeeSchedule | SchedulingInput",
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best=None,
    config: SolverConfig | None = None,
    constraints=None,
) -> "EmployeeSchedule | ScheduleSolution":
    """Solve `schedule` and return it solved.

    An `EmployeeSchedule` is solved in place; its score is ``schedule.score``. A `models.SchedulingInput` is not
    changed: it is solved as a request (`solve_request`) and a new `models.ScheduleSolution` comes back.
    ``on_new_best`` is refused for a model, because a request has no callback. With an optimaru API key set, a
    model is solved on the API.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``on_new_best(step, score)`` is called on every new
    best solution. ``full_assert`` checks every incremental score against a full recompute (debugging, much
    slower).

    ``constraints`` is the cost function, None = the default constraints: a list of specs (see
    `optimaru.employee_scheduling.constraints`) or a `DecomposedCalculator`. A calculator holds the state of one
    search, so it runs one start whatever ``parallel_solver_count`` says::

        from optimaru.employee_scheduling.constraints import get_constraints
        es.solve(schedule, constraints=get_constraints())
    """
    if not isinstance(schedule, EmployeeSchedule):
        raise TypeError(
            f"schedule must be an EmployeeSchedule or a models.SchedulingInput: {type(schedule)!r} (models.solve_request solves a models.ScheduleRequest)"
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
    )
    if constraints is None:
        Solver(cfg).solve(schedule)
    elif isinstance(constraints, DecomposedCalculator):
        Solver(cfg).solve(schedule, constraints)
    else:
        Solver(cfg).solve_with_constraints(schedule, constraints)
    return schedule
