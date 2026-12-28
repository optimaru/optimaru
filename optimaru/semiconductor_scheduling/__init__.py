"""Semiconductor fab scheduling: lots follow re-entrant routes over alternative tools, batch tools included, with
sequence-dependent setups, transport between tools, queue-time limits, downtime, auxiliary resources and pinned
operations.

The decisions are a machine option and a priority rank per operation, in one integer (``rank * K + slot``). A
serial decoder turns them into the schedule, ``assignments``.

At the default weights, hard is the sum of the 14 hard constraints and soft = -(preference + minimum batch fill
+ load imbalance + 10 x weighted tardiness + cycle time + makespan). `constraint_info()` lists the constraints
with their default levels and weights.

Usage::

    import optimaru.semiconductor_scheduling as fab
    from optimaru.semiconductor_scheduling.models import SemiconductorScheduleModel

    problem = SemiconductorScheduleModel.model_validate(data)
    problem = fab.solve(problem, time_limit_seconds=5.0, random_seed=42)   # a new, solved model
    print(problem.score_hard, problem.score_soft, problem.makespan, problem.assignments[0])

``solve`` and ``calculate_score`` take the model or the engine object (``problem.to_core()``).
"""

from __future__ import annotations

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._placements import wrap as _wrap_placements
from .._solve import check_parameters, solve_in_place, solver_config
from . import _core
from ._core import (
    AcceptorType,
    Assignment,
    AuxiliaryResource,
    ConstraintInfo,
    Lot,
    Machine,
    MachineOption,
    Operation,
    Score,
    SemiconductorSchedule,
    SetupTime,
    Solver,
    SolverConfig,
    TimeWindow,
    TransportTime,
    constraint_info,
    list_constraints,
)
from .constraints import get_constraints as _get_constraints
from .models import (
    AssignmentModel,
    SemiconductorScheduleModel,
    disruption,
    search_values,
    solve_request,
    with_initial_solution,
)
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "AcceptorType",
    "Assignment",
    "AuxiliaryResource",
    "ConstraintInfo",
    "Lot",
    "Machine",
    "MachineOption",
    "Operation",
    "Score",
    "SemiconductorSchedule",
    "SetupTime",
    "Solver",
    "SolverConfig",
    "TimeWindow",
    "TransportTime",
    "calculate_score",
    "constraint_costs",
    "constraint_info",
    "constraint_items",
    "disruption",
    "explain_placements",
    "list_constraints",
    "recommend_placements",
    "solve",
    "solve_request",
    "with_initial_solution",
]


def _core_of(problem):
    """(engine object, the model to write back into or None)."""
    if isinstance(problem, _core.SemiconductorSchedule):
        return problem, None
    if isinstance(problem, SemiconductorScheduleModel):
        return problem.to_core(), problem
    raise TypeError(
        f"problem must be a SemiconductorSchedule or a models.SemiconductorScheduleModel: {type(problem)!r}"
    )


def _write_scores(model, core) -> None:
    scored = core.scored
    model.makespan = core.makespan if scored else None
    model.total_weighted_tardiness = core.total_weighted_tardiness if scored else None
    model.total_cycle_time = core.total_cycle_time if scored else None
    model.score_hard = core.score.hard if scored else None
    model.score_soft = core.score.soft if scored else None


def _assignment_models(core, assignments):
    machines = core.machines
    lots = core.lots
    return [
        AssignmentModel(
            lot_id=lots[item.lot].id,
            operation_id=lots[item.lot].operations[item.operation].id,
            machine_id=machines[item.machine].id,
            start=item.start,
            end=item.end,
            batch_id=item.batch_id,
        )
        for item in assignments
    ]


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("semiconductor-scheduling", SemiconductorScheduleModel)
def solve(
    problem: _Problem,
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
    """Solve `problem` and return it solved.

    A `SemiconductorSchedule` is solved in place; a `models.SemiconductorScheduleModel` is not changed: a new
    solved model comes back. The score is ``.score`` of the engine object, ``score_hard`` / ``score_soft`` of
    the model.

    The input assignments are ignored without a warm start. With one (see `with_initial_solution`) the search
    starts from them, and a complete one comes back unchanged unless the search finds a strictly better
    schedule.

    ``config`` holds the base settings (None = the engine's defaults: 30 s, simulated annealing); the other
    keywords override it. A time limit of 0 returns the start unchanged. ``stop_at_first_feasible`` stops as
    soon as hard is 0. ``on_new_best(step, score)`` is called on every new best solution.

    ``constraints`` is the cost function (see `optimaru.semiconductor_scheduling.constraints`), None = the 20
    defaults. A model that sets a parameter whose costs the selection leaves out is refused with ValueError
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
    core, model = _core_of(problem)
    if model is not None:
        constraints = check_parameters(
            _parameter_uses(model),
            constraints,
            _get_constraints,
            lambda picks: _core.constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(model, plan),
        )
    solve_in_place(Solver(cfg), core, constraints)
    if model is None:
        return problem
    # The caller's model stays the problem it was.
    solved = model.model_copy(deep=True)
    solved.assignments = _assignment_models(core, core.assignments)
    _write_scores(solved, core)
    solved.warm_start = False  # a seed is used once
    return solved


def calculate_score(problem, constraints=None) -> Score:
    """Score ``problem.assignments`` with the default constraints or with ``constraints``.

    Also stores makespan, total_weighted_tardiness, total_cycle_time and the score on `problem`. The totals
    always come from every constraint.
    """
    core, model = _core_of(problem)
    score = _core.calculate_score(core, constraints)
    if model is not None:
        _write_scores(model, core)
    return score


def constraint_costs(problem, constraints=None) -> dict:
    """Raw cost of every constraint on ``problem.assignments``: ``{key: {"costs": [total], "weight", "exponent",
    "offset", "clip", "global", "level", ...}}``. Every constraint is global, so ``costs`` has one total
    (`constraint_items` lists it per item).

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key ``"<name>#<k>"``. `constraints.score()` turns it into a score.
    """
    core, _model = _core_of(problem)
    return _core.constraint_costs(core, constraints)


recommend_placements, explain_placements = _wrap_placements(
    lambda problem: _core_of(problem)[0], _core.recommend_placements, _core.explain_placements, __name__
)


def constraint_items(problem) -> dict[str, list[int]]:
    """The raw costs of every constraint per item (a lot, route pair, machine, window, ...); they add up to the
    ``constraint_costs`` totals.
    """
    core, _model = _core_of(problem)
    return _core.constraint_items(core)


# The decoder, for the tests.


def _operation_rows(problem):
    """The operation rows: (lot, route position, operation), lot order then route order."""
    return [(lot, index, operation) for lot in problem.lots for index, operation in enumerate(lot.operations)]


def _construct(problem, choices: list[int], ranks: list[int]):
    """Decode (choices, ranks) into a list of `models.AssignmentModel`."""
    core, _model = _core_of(problem)
    return _assignment_models(core, _core.decode(core, list(choices), list(ranks)))


def _seed_state(problem, rows, choices: list[int]) -> tuple[list[int], list[int]]:
    """``problem.assignments`` as a (choices, ranks) search state. Of ``rows`` only the length is checked."""
    core, _model = _core_of(problem)
    if len(rows) != core.row_count():
        raise ValueError("rows must be the problem's operation rows")
    selected, ranks = _core.seed_state(core, list(choices))
    return list(selected), list(ranks)
