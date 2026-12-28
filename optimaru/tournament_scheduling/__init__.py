"""Tournament scheduling: give the match slots of every day to teams, so that no team plays twice a day or on a day
it cannot, and the matches are spread evenly.

The decision is `TeamAssignment.team`, a team index (-1 = unassigned). At the default weights::

    hard    pairs of slots one team has on one day + unavailable days a team plays on
    medium  unfairness of the number of slots per team
    soft    unfairness of the number of meetings per pair of teams

The engine has two levels, so medium is folded into soft: ``soft = -(medium * MEDIUM_SCALE + raw soft)``, with
MEDIUM_SCALE = 1e6. `constraint_info()` lists the constraints with their default levels and weights.

Usage::

    import optimaru.tournament_scheduling as ts
    from optimaru.tournament_scheduling.models import generate_demo_data

    schedule = generate_demo_data()  # 7 teams, 18 days x 4 slots
    result = ts.solve(schedule, time_limit_seconds=5.0, random_seed=42)
    print(result.score_hard, result.score_soft)

`solve` takes the model or the engine object (`TournamentSchedule`).
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    MEDIUM_SCALE,
    ConstraintInfo,
    Day,
    Score,
    Solver,
    SolverConfig,
    Team,
    TeamAssignment,
    TournamentSchedule,
    UnavailabilityPenalty,
    calculate_score,
    constraint_costs,
    constraint_info,
    explain_placements,
    list_constraints,
    recommend_placements,
    unfairness,
)
from .constraints import get_constraints as _get_constraints
from .models import TournamentScheduleModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "MEDIUM_SCALE",
    "ConstraintInfo",
    "Day",
    "Score",
    "Solver",
    "SolverConfig",
    "Team",
    "TeamAssignment",
    "TournamentSchedule",
    "UnavailabilityPenalty",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "disruption",
    "explain_placements",
    "list_constraints",
    "recommend_placements",
    "solve",
    "solve_request",
    "unfairness",
    "with_initial_solution",
]


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("tournament-scheduling", TournamentScheduleModel)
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

    A `_core.TournamentSchedule` is solved in place; a `models.TournamentScheduleModel` is not changed: a new
    solved model comes back. The score is ``.score`` (``.hard``, ``.soft``) of the engine object, ``score_hard``
    / ``score_soft`` of the model.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``on_new_best(step, score)`` is called on every new
    best solution. ``full_assert`` checks every incremental score against a full recompute (debugging, much
    slower).

    ``constraints`` is the cost function (see `optimaru.tournament_scheduling.constraints`), None = the
    defaults::

        from optimaru.tournament_scheduling.constraints import get_constraints
        ts.solve(schedule, constraints=get_constraints())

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
    if isinstance(schedule, TournamentSchedule):
        solve_in_place(Solver(cfg), schedule, constraints)
        return schedule
    if isinstance(schedule, TournamentScheduleModel):
        core = schedule.to_core()
        constraints = check_parameters(
            _parameter_uses(schedule),
            constraints,
            _get_constraints,
            lambda picks: constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(schedule, plan),
        )
        solve_in_place(Solver(cfg), core, constraints)
        return TournamentScheduleModel.from_core(core)
    raise TypeError(f"schedule must be a TournamentSchedule or a TournamentScheduleModel: {type(schedule)!r}")
