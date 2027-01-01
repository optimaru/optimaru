"""The steps the use cases' ``solve()`` functions share (docs/solving.md)::

    from .._solve import solve_in_place, solve_model, solver_config

    def solve(problem, *, time_limit_seconds=None, ..., config=None, constraints=None):
        cfg = solver_config(SolverConfig, config, time_limit_seconds=time_limit_seconds, ...)
        if isinstance(problem, KnapsackProblem):  # compiled
            solve_in_place(Solver(cfg), problem, constraints)
            return problem
        core = solve_model(Solver(cfg), problem, constraints, _parameter_uses, ...)
        return KnapsackProblemModel.from_core(core)

The time limit counts from the call: `solve_clock` marks when a ``solve()`` or ``solve_request()`` began (the
decorators of `optimaru._api` open it), and `stamp_start` puts that on every ``SolverConfig`` made for the call,
so building the problem is inside ``stop.time_limit_seconds`` too.

`compile_references` and `disruption_report` are the shared part of replanning with a ``DisruptionCost``.
"""

import contextlib
import copy
import dataclasses
import time
from collections.abc import Callable, Iterator, Mapping, Sequence
from contextvars import ContextVar
from typing import Any, Generic, NamedTuple, TypedDict, TypeVar

from ._constraint import require_costs

__all__ = [
    "FIRST_FEASIBLE_LIMIT",
    "FIRST_FEASIBLE_LIMIT_WITH_MEDIUM",
    "DisruptionReport",
    "SolveKeywords",
    "check_parameters",
    "compile_references",
    "disruption_report",
    "solve_clock",
    "solve_in_place",
    "solve_model",
    "solver_config",
    "stamp_start",
]

#: When the ``solve()`` / ``solve_request()`` call in progress began (`time.monotonic`), or None outside one.
#: Per thread and task.
_call_started: ContextVar[float | None] = ContextVar("optimaru_call_started", default=None)


@contextlib.contextmanager
def solve_clock(started: float | None = None) -> Iterator[None]:
    """Count the time limit of the solve inside from now (or from ``started``, a `time.monotonic` reading). An
    inner call keeps the outer one's start.
    """
    if _call_started.get() is not None:
        yield
        return
    token = _call_started.set(time.monotonic() if started is None else started)
    try:
        yield
    finally:
        _call_started.reset(token)


def stamp_start(cfg: Any) -> Any:
    """Let the time limit of ``cfg`` count from the start of the call in progress; return ``cfg``.

    Outside a call (`solve_clock`) ``cfg`` is left as it is, and its limit counts from the start of the search.
    The start is given on the engine's clock: its now, less the time the call has taken so far.
    """
    started = _call_started.get()
    if started is None:
        return cfg
    elapsed_ns = int((time.monotonic() - started) * 1e9)
    cfg._set_started_at_ns(type(cfg)._clock_ns() - elapsed_ns)
    return cfg


#: The name of the disruption constraint, the same in every use case.
DISRUPTION = "disruption_cost"

_Config = TypeVar("_Config")

#: ``stop.target_score`` for "stop at the first feasible solution" on a (hard, soft) score: hard 0, and no floor
#: on soft.
FIRST_FEASIBLE_LIMIT: tuple[float, ...] = (0, float("-inf"))
#: The same on a (hard, medium, soft) score of integers: -(2**63) is no floor on medium and soft.
FIRST_FEASIBLE_LIMIT_WITH_MEDIUM: tuple[int, ...] = (0, -(2**63), -(2**63))


class SolveKeywords(TypedDict, Generic[_Config], total=False):
    """The keywords of every ``solve()``, for the overloads of one that takes a compiled problem or a model."""

    time_limit_seconds: float | None
    random_seed: int | None
    parallel_solver_count: int | None
    stop_at_first_feasible: bool
    full_assert: bool
    on_new_best: Any
    config: _Config | None
    constraints: Any


def solver_config(
    config_type: type[_Config],
    config: Any = None,
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best: Callable[..., Any] | None = None,
    first_feasible_limit: tuple[float, ...] = FIRST_FEASIBLE_LIMIT,
) -> _Config:
    """The ``SolverConfig`` of one ``solve()`` call: a copy of ``config`` (or the defaults of ``config_type()``)
    with the keyword arguments applied. ``config`` may be a ``models.SolveConfig`` too, which has ``to_core()``.

    A keyword left at its default keeps the base setting. ``stop_at_first_feasible`` sets ``stop.target_score``
    to ``first_feasible_limit``, which a use case with more score levels passes itself. ``full_assert`` only
    turns the check on, never off.
    """
    if hasattr(config, "to_core"):
        config = config.to_core()
    if config is not None and not isinstance(config, config_type):
        raise TypeError(f"config must be a {config_type.__module__}.SolverConfig, not a {type(config).__name__}")
    cfg = config_type() if config is None else stamp_start(copy.copy(config))
    if time_limit_seconds is not None:
        cfg.stop.time_limit_seconds = time_limit_seconds
    if random_seed is not None:
        cfg.run.random_seed = random_seed
    if parallel_solver_count is not None:
        cfg.run.parallel_solver_count = parallel_solver_count
    if stop_at_first_feasible:
        cfg.stop.target_score = first_feasible_limit
    if full_assert:
        cfg.run.full_assert = True
    if on_new_best is not None:
        cfg.run.on_new_best = on_new_best
    return cfg


def solve_in_place(solver: Any, problem: Any, constraints: Any = None) -> None:
    """Solve the compiled ``problem`` in place with ``solver``, the use case's ``Solver(config)``. ``constraints``
    is a selection, or ``None`` for the defaults.
    """
    if constraints is None:
        solver.solve(problem)
    else:
        solver.solve_with_constraints(problem, constraints)


def check_parameters(
    uses: Any,
    constraints: Any,
    get_constraints: Callable[[Any], Any],
    check_picks: Callable[[Any], Any] | None = None,
    *,
    reference: Callable[[Any], Any] | None = None,
) -> list | None:
    """Refuse parameters the selection gives no effect; return ``constraints`` to hand on to the solve.

    ``uses`` is the use case's ``models.parameter_uses(model)``, ``get_constraints`` its function of that name,
    and ``check_picks(picks)`` scores the picks once, so a pick the engine refuses is reported first
    (`optimaru._constraint.require_costs`). ``constraints`` is read once into a list, which the caller passes on
    in its place. ``reference(plan)`` compiles the reference plan of a ``DisruptionCost`` pick
    (`compile_references`).
    """
    constraints = None if constraints is None else list(constraints)
    if reference is not None:
        constraints = compile_references(constraints, reference)
    require_costs(
        uses,
        get_constraints(constraints),
        check_picks=None if check_picks is None else (lambda: check_picks(constraints)),
    )
    return constraints


def solve_model(
    solver: Any,
    model: Any,
    constraints: Any,
    parameter_uses: Callable[[Any], Any],
    get_constraints: Callable[[Any], Any],
    constraint_costs: Callable[[Any, Any], Any],
    disruption_reference: Callable[[Any, Any], Any],
) -> Any:
    """Compile ``model``, solve that with ``solver`` and return it: the caller reads the solution from it. ``model``
    is not changed. The functions are the use case's own of those names; its constraints are checked first
    (`check_parameters`).
    """
    core = model.to_core()
    constraints = check_parameters(
        parameter_uses(model),
        constraints,
        get_constraints,
        lambda picks: constraint_costs(core, picks),
        reference=lambda plan: disruption_reference(model, plan),
    )
    solve_in_place(solver, core, constraints)
    return core


# Minimal-disruption replanning: the reference plan of a DisruptionCost pick


def _is_plan(value: Any) -> bool:
    """A reference given in the use case's own model: a pydantic model or its JSON dict."""
    return isinstance(value, Mapping) or callable(getattr(value, "model_dump", None))


def compile_references(constraints: Any, compile: Callable[[Any], Any]) -> list | None:
    """``constraints`` with the reference of every ``DisruptionCost`` pick compiled.

    A solved model or its dict becomes ``compile(reference)``, the compiled problem holding that plan, matched
    by id. A compiled reference, plain values and every other pick are left as they are. Returns a new list
    (None stays None).
    """
    if constraints is None:
        return None
    picks = []
    for pick in constraints:
        reference = getattr(pick, "reference", None)
        if getattr(pick, "name", None) == DISRUPTION and reference is not None and _is_plan(reference):
            compiled = compile(reference)
            if dataclasses.is_dataclass(pick) and not isinstance(pick, type):
                pick = dataclasses.replace(pick, reference=compiled)
            else:  # a duck-typed pick
                pick = copy.copy(pick)
                pick.reference = compiled
        picks.append(pick)
    return picks


class DisruptionReport(NamedTuple):
    """How far a plan moved from a reference plan: what every use case's ``disruption()`` returns.

    ``changed`` counts the entities (elements, on lists) that left their value (list) in the reference: what
    ``DisruptionCost`` charges 1 for. ``by_unit`` splits it by the value or list they left. ``reordered`` (lists
    only, else None) counts the elements whose predecessor differs: what ``predecessor_weight`` prices.
    """

    changed: int
    by_unit: dict[Any, int]
    reordered: int | None = None


def disruption_report(
    constraint_costs: Callable[[Any, list], Mapping[str, Any]],
    spec_type: type,
    plan: Any,
    reference: Any,
    units: Sequence[Any] | None = None,
) -> DisruptionReport:
    """The `DisruptionReport` of `plan` against `reference`, two compiled problems of one problem.

    ``constraint_costs`` is the use case's and ``spec_type`` its ``DisruptionCost``, so the report counts
    exactly what a solve weighs. ``units`` names the values or lists in their engine order; None keys
    ``by_unit`` by index.
    """
    lists = any(field.name == "predecessor_weight" for field in dataclasses.fields(spec_type))
    moved = constraint_costs(plan, [spec_type(reference=reference)])[DISRUPTION]["costs"]
    by_unit = {}
    for index, count in enumerate(moved):
        if count:
            by_unit[index if units is None else units[index]] = round(count)
    reordered = None
    if lists:
        both = constraint_costs(plan, [spec_type(reference=reference, predecessor_weight=1.0)])[DISRUPTION]["costs"]
        reordered = round(sum(both) - sum(moved))
    return DisruptionReport(round(sum(moved)), by_unit, reordered)
