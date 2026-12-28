"""Bed allocation: give every patient stay a bed, without double bookings, in rooms and departments that suit the
patient.

The decision is `Stay.bed`::

    -1                          unassigned, costs nothing (the construction places it)
    0..bed_count()-1            a bed index
    bed_count() (no_bed_value)  "no bed": the stay is left without one

The score has three levels, compared hard first: hard is the violations (0 = feasible), medium the nights of
stays without a bed, soft the preferences. The engine has two, so medium is folded into soft: ``engine.soft =
medium * 10**9 + soft``.

`constraint_info()` lists the constraints with their default levels and weights.

Usage::

    import optimaru.bed_allocation as ba
    from optimaru.bed_allocation.demo import generate_demo_data

    plan = generate_demo_data()                     # models.BedPlanModel
    result = ba.solve(plan, time_limit_seconds=10.0, random_seed=42)
    print(result.score_hard, result.score_medium, result.score_soft)
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    Bed,
    BedPlan,
    ConstraintInfo,
    Department,
    Gender,
    GenderLimitation,
    Room,
    Score,
    Solver,
    SolverConfig,
    Stay,
    calculate_score,
    constraint_costs,
    constraint_info,
    explain_placements,
    list_constraints,
    recommend_placements,
)
from .constraints import get_constraints as _get_constraints
from .models import BedPlanModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.perturbation, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "Bed",
    "BedPlan",
    "ConstraintInfo",
    "Department",
    "Gender",
    "GenderLimitation",
    "Room",
    "Score",
    "Solver",
    "SolverConfig",
    "Stay",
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
    # Stop at hard 0: -(2**63) on medium and soft means no floor there.
    return solver_config(SolverConfig, first_feasible_limit=(0, -(2**63), -(2**63)), **settings)


# solve() returns the type it was given: the compiled problem or its pydantic model.
_Problem = TypeVar("_Problem")


@_api.model_solve("bed-allocation", BedPlanModel)
def solve(
    plan: _Problem,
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
    """Solve `plan` and return it solved.

    A `_core.BedPlan` is solved in place; a `models.BedPlanModel` is not changed: a new solved model comes back.
    The score is ``.score`` (``.hard``, ``.medium``, ``.soft``) of the engine object, ``score_hard`` /
    ``score_medium`` / ``score_soft`` of the model.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it.
    ``stop_at_first_feasible`` stops as soon as hard is 0. ``on_new_best(step, score)`` is called on every new
    best solution. ``full_assert`` checks every incremental score against a full recompute (debugging, much
    slower).

    ``constraints`` is the cost function (see `optimaru.bed_allocation.constraints`), None = the defaults::

        from optimaru.bed_allocation.constraints import UnassignedStaysCost, get_constraints
        ba.solve(plan, constraints=get_constraints())
        # unassigned nights as soft instead of medium:
        others = [spec for spec in get_constraints() if spec.name != "unassigned_stays_cost"]
        ba.solve(plan, constraints=[*others, UnassignedStaysCost(level="soft")])

    The scores report each constraint on the level the selection gave it.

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
    if isinstance(plan, BedPlan):
        solve_in_place(Solver(cfg), plan, constraints)
        return plan
    if not isinstance(plan, BedPlanModel):
        raise TypeError(f"plan must be a BedPlan or a models.BedPlanModel: {type(plan)!r}")
    core_plan = plan.to_core()
    constraints = check_parameters(
        _parameter_uses(plan),
        constraints,
        _get_constraints,
        lambda picks: constraint_costs(core_plan, picks),
        reference=lambda earlier: _disruption_reference(plan, earlier),
    )
    solve_in_place(Solver(cfg), core_plan, constraints)
    return BedPlanModel.from_core(core_plan)
