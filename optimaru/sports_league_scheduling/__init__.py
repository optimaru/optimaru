"""Sports league scheduling: give every match of the league a round.

The decision is `Match.round`, a position in `LeagueSchedule.rounds` (-1 = unassigned). A solve changes it and
`score` in place::

    import optimaru.sports_league_scheduling as sl

    schedule = sl.generate_demo_data()
    sl.solve(schedule, time_limit_seconds=10.0, random_seed=42,
             stop_at_first_feasible=True)
    print(schedule.score, schedule.assignment())

At the default weights::

    hard = -(team conflicts + home runs of 4 or more rounds + away runs of 4 or more rounds
             + return matches in the very next round)
    soft = -(km the teams travel + 1000 x classic matches on a workday)

`constraint_info()` lists the constraints with their default levels and weights, and
`constraint_costs(schedule)` gives the raw cost of each. The pydantic models are in
`optimaru.sports_league_scheduling.models`.
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    ConstraintInfo,
    LeagueSchedule,
    Match,
    Round,
    Score,
    Solver,
    SolverConfig,
    Team,
    calculate_score,
    constraint_costs,
    constraint_info,
    explain_placements,
    list_constraints,
    recommend_placements,
)
from .constraints import get_constraints as _get_constraints
from .demo import generate_demo_data
from .models import LeagueScheduleModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "ConstraintInfo",
    "LeagueSchedule",
    "Match",
    "Round",
    "Score",
    "Solver",
    "SolverConfig",
    "Team",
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


@_api.model_solve("sports-league-scheduling", LeagueScheduleModel)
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

    A `LeagueSchedule` is solved in place; a `models.LeagueScheduleModel` is not changed: a new solved model
    comes back.

    ``config`` holds the base settings, a `SolverConfig` or a `models.SolveConfig` (None = the engine's
    defaults: 30 s); the other keywords override it. ``stop_at_first_feasible`` stops as soon as hard is 0.
    ``full_assert`` checks every incremental score against a full recompute (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.sports_league_scheduling.constraints`), None = the
    defaults::

        from optimaru.sports_league_scheduling.constraints import get_constraints
        sl.solve(schedule, constraints=get_constraints())

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`). A `LeagueSchedule` is not checked.
    """
    if config is not None and not isinstance(config, SolverConfig):
        if not hasattr(config, "to_core"):
            raise ValueError("config must be a SolverConfig or an object with to_core()")
        config = config.to_core()  # a models.SolveConfig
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
    if isinstance(schedule, LeagueSchedule):
        solve_in_place(Solver(cfg), schedule, constraints)
        return schedule
    if isinstance(schedule, LeagueScheduleModel):
        core = schedule.to_core()
        constraints = check_parameters(
            _parameter_uses(schedule),
            constraints,
            _get_constraints,
            lambda picks: constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(schedule, plan),
        )
        solve_in_place(Solver(cfg), core, constraints)
        return LeagueScheduleModel.from_core(core)
    raise TypeError(f"schedule must be a LeagueSchedule or a models.LeagueScheduleModel: {type(schedule)!r}")
