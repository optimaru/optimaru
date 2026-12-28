"""Box sizing: which box sizes to stock, so that every parcel ships in one of them and the least air is shipped.

The decision is `Parcel.box`, a box index (-1 = unassigned). A parcel fits a box when its three sides, sorted,
are each at most the box's sorted sides (any rotation). At the default weights::

  hard = -(length by which parcels exceed their box, over the sorted sides
           + parcel weight above the box's max_weight
           + distinct boxes in use above max_box_types)
  soft = -(quantity x (box volume - parcel volume), over the parcels
           + quantity x the box's cost, over the parcels)

Three soft costs are off until picked with a weight: `box_type_cost` (one more size in stock), `board_area_cost`
and `shipping_cost` (by billed weight).

Weights come from the constraints of a solve (`optimaru.box_sizing.constraints`); `constraint_info()` lists them
with their defaults.

Usage::

    import optimaru.box_sizing as bs

    problem = bs.generate_demo_data()               # models.BoxSizingProblemModel
    solved = bs.solve(problem, time_limit_seconds=2.0, random_seed=42)   # a new, solved model
    print(solved.box_types_used, solved.void_volume, solved.fill_ratio)
    print([(box.id, box.parcels) for box in solved.boxes if box.parcels])
"""

from typing import TypeVar

from .. import _api
from .._config import grouped as _grouped
from .._solve import check_parameters, solve_in_place, solver_config
from ._core import (
    Box,
    BoxSizingProblem,
    ConstraintInfo,
    Parcel,
    RateBreak,
    RateTable,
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
from .demo import generate_demo_data
from .models import BoxSizingProblemModel, disruption, solve_request, with_initial_solution
from .models import disruption_reference as _disruption_reference
from .models import parameter_uses as _parameter_uses

# The settings by stage of the solve (optimaru._config): config.stop, config.custom_moves, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "Box",
    "BoxSizingProblem",
    "ConstraintInfo",
    "Parcel",
    "RateBreak",
    "RateTable",
    "Score",
    "Solver",
    "SolverConfig",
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


@_api.model_solve("box-sizing", BoxSizingProblemModel)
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

    A `BoxSizingProblem` is solved in place; a `models.BoxSizingProblemModel` is not changed: a new solved model
    comes back. The score is ``.score`` (``.hard``, ``.soft``) of the engine object, ``score_hard`` /
    ``score_soft`` of the model.

    ``config`` holds the base settings (None = the engine's defaults: 30 s); the other keywords override it. A
    time limit of 0 returns the construction (or a complete warm start) unchanged. ``stop_at_first_feasible``
    stops as soon as hard is 0. ``full_assert`` checks every incremental score against a full recompute
    (debugging, much slower).

    ``constraints`` is the cost function (see `optimaru.box_sizing.constraints`), None = the defaults::

        from optimaru.box_sizing.constraints import BoxTypeCost, get_constraints
        bs.solve(problem, constraints=[
            BoxTypeCost(weight=2_000_000) if spec.name == "box_type_cost" else spec
            for spec in get_constraints()
        ])

    A model that sets a parameter whose costs the selection leaves out is refused with ValueError
    (`models.parameter_uses`). So are a parcel that fits none of the candidate boxes (by size and weight), more
    required boxes than `max_box_types`, and values out of range.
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
    if isinstance(problem, BoxSizingProblem):
        solve_in_place(Solver(cfg), problem, constraints)
        return problem
    if isinstance(problem, BoxSizingProblemModel):
        core = problem.to_core()
        constraints = check_parameters(
            _parameter_uses(problem),
            constraints,
            _get_constraints,
            lambda picks: constraint_costs(core, picks),
            reference=lambda plan: _disruption_reference(problem, plan),
        )
        solve_in_place(Solver(cfg), core, constraints)
        return BoxSizingProblemModel.from_core(core)
    raise TypeError(f"problem must be a BoxSizingProblem or a models.BoxSizingProblemModel: {type(problem)!r}")
