"""Employee shift scheduling — C++ wrapper on the optimaru engine, with Python helpers.

`Employee`, `Shift`, `EmployeeSchedule`, `Score`, `Solver`, `SolverConfig`,
`calculate_score`, `constraint_costs`, `constraint_info` and `minutes` come from
the compiled pybind11 module (`_core`). The cost function is assembled from
constraint specs (see `constraints.py`, one class per constraint):
`DecomposedCalculator([RequiredSkillCost(), UndesiredDayCost(weight=2.0), ...])`
— or by name via `DecomposedCalculator().add("undesired_day_cost", weight=2.0)` /
`default_calculator()`. `constraint_info()` lists all 30 constraints with their
C++ default level and weight (the eight defaults first); `list_constraints()`
the names the constraint factory accepts. `solve(schedule, ...)` solves a schedule in
place and returns it; `make_random_roster`, `summary` and `to_dataframe` are
pure-Python conveniences.

The JSON-friendly request/solution layer is `optimaru.employee_scheduling.models` (pydantic);
`optimaru.employee_scheduling.demo.generate_demo_data` builds a sample request and
`with_initial_solution` restarts a solve from an earlier result.
"""

from .. import _api
from .._config import grouped as _grouped
from .._models import solve_as_request as _solve_as_request
from .._solve import solver_config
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
)
from .helpers import list_constraints, make_random_roster, summary, to_dataframe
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
    """High-level API that solves `schedule` in place and returns it.

    `schedule` may also be the problem as a pydantic model, a `models.SchedulingInput`: it is solved as
    `solve_request` solves the request these keywords describe, and the solution comes back
    as a new `models.ScheduleSolution`; the model is not changed. ``config`` then travels as the
    settings that differ from the defaults, and ``on_new_best`` is refused (a request has
    no callback). With an optimaru API key set, a model is solved on the API.

    ``config`` becomes the base settings (`SolverConfig`; None = engine defaults,
    a 30 s budget). Explicit keyword arguments override config.
    ``stop_at_first_feasible`` stops as soon as hard 0 is reached, ``full_assert``
    re-verifies every incremental score against a full recompute (a debugging aid,
    much slower), and ``on_new_best(step, score)`` is called on every new best.

    ``constraints`` picks the cost function directly: a list of constraint specs
    (see `optimaru.employee_scheduling.constraints`) or a `DecomposedCalculator`.
    Only the listed constraints are scored; None uses the eight default constraints at
    their default weights. A `DecomposedCalculator` keeps the state of one search, so a
    solve on one runs one start whatever ``parallel_solver_count`` says::

        from optimaru.employee_scheduling.constraints import get_constraints
        es.solve(schedule, constraints=get_constraints())

    The score is on the result: ``schedule.score``.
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
        Solver(cfg).solve_with_constraints(schedule, list(constraints))
    return schedule
