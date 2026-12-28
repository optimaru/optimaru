"""Meeting scheduling: give every meeting a starting time grain (15 minutes) and a room.

A `MeetingSchedule` is problem and solution in one object, and each assignment's ``grain_room`` is the decision:
``time_grain_pos * room_count + room_index`` (-1 = unassigned). `solve` changes it and `score` in place::

    import optimaru.meeting_scheduling as ms

    schedule = ms.generate_demo_data()  # 24 meetings
    ms.solve(schedule, time_limit_seconds=10.0, random_seed=42)
    print(schedule.score.hard, schedule.score.soft)

The score has 5 hard, 2 medium and 5 soft constraints. The engine's soft level holds both of the last: ``soft =
-(medium * MEDIUM_SCALE + raw soft)`` with MEDIUM_SCALE = 1e6. `constraint_costs(schedule)` gives the raw cost
of each, and `constraint_info()` the default levels and weights.

`optimaru.meeting_scheduling.models` has the same shapes in pydantic, for JSON.
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    GRAIN_LENGTH_IN_MINUTES,
    MEDIUM_SCALE,
    ConstraintInfo,
    Meeting,
    MeetingAssignment,
    MeetingSchedule,
    Person,
    Room,
    Score,
    Solver,
    SolverConfig,
    TimeGrain,
    calculate_score,
    constraint_costs,
    constraint_info,
    demo_data,  # the former name
    explain_placements,
    generate_demo_data,
    list_constraints,
    recommend_placements,
)
from .constraints import get_constraints as _get_constraints
from .models import MeetingScheduleModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (`optimaru._config`): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "GRAIN_LENGTH_IN_MINUTES",
    "MEDIUM_SCALE",
    "ConstraintInfo",
    "Meeting",
    "MeetingAssignment",
    "MeetingSchedule",
    "Person",
    "Room",
    "Score",
    "Solver",
    "SolverConfig",
    "TimeGrain",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "disruption",
    "explain_placements",
    "generate_demo_data",
    "list_constraints",
    "recommend_placements",
    "solve",
    "solve_request",
    "with_initial_solution",
]


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("meeting-scheduling", MeetingScheduleModel)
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

    A `MeetingSchedule` is solved in place; a `models.MeetingScheduleModel` is not changed: a new solved model
    comes back.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``full_assert`` checks every incremental score
    against a full recompute (debugging, much slower).

    ``parallel_solver_count`` runs that many independent starts, start i with ``random_seed + i``, and returns
    the best. ``on_new_best`` reports the first start only, so the result can be better than the last score it
    got.

    ``constraints`` is the cost function (see `optimaru.meeting_scheduling.constraints`), None = the defaults::

        from optimaru.meeting_scheduling.constraints import get_constraints
        ms.solve(schedule, constraints=get_constraints())

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`).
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
    if isinstance(schedule, MeetingSchedule):
        solve_in_place(Solver(cfg), schedule, constraints)
        return schedule
    if isinstance(schedule, MeetingScheduleModel):
        core = schedule.to_core()
        constraints = check_parameters(
            _parameter_uses(schedule),
            constraints,
            _get_constraints,
            lambda picks: constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(schedule, plan),
        )
        solve_in_place(Solver(cfg), core, constraints)
        return MeetingScheduleModel.from_core(core)
    raise TypeError(f"schedule must be a MeetingSchedule or a MeetingScheduleModel: {type(schedule)!r}")
