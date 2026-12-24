"""The steps the use cases' ``solve()`` functions share.

``optimaru.<use case>.solve(problem, *, time_limit_seconds, random_seed,
parallel_solver_count, stop_at_first_feasible, full_assert, on_new_best, config,
constraints)`` is one contract (docs/use-cases/README.md, "One way to solve"). The two
steps that are the same from one use case to the next are here, and a package's
``__init__.py`` calls them::

    from .._solve import solve_in_place, solver_config

    def solve(problem, *, time_limit_seconds=None, ..., config=None, constraints=None):
        cfg = solver_config(SolverConfig, config, time_limit_seconds=time_limit_seconds, ...)
        solve_in_place(Solver(cfg), problem, constraints)
        return problem

Which problem types a use case takes, and what it returns for each of them, stays in
its own ``solve()``. So does the solver call of employee scheduling, whose
``constraints=`` may be a calculator the caller built, and of school timetabling, which
checks its picks first.

Minimal-disruption replanning is written here once as well: `compile_references` turns
the reference plan of a ``DisruptionCost`` pick (a solved model or its dict) into the
compiled problem the engine reads, through the use case's ``with_initial_solution``
(``check_parameters`` calls it when given ``reference=``), and `disruption_report` is the
body of every use case's ``disruption()``.

The time limit counts from the call: `solve_clock` marks the moment a ``solve()`` or
``solve_request()`` was called (the decorators of `optimaru._api` open it), and every
``SolverConfig`` made or copied for that call carries it (`stamp_start`, from
`solver_config` and from the ``SolverConfig`` constructor), so reading the request and
building the problem are inside ``stop.time_limit_seconds`` too.
"""

import contextlib
import copy
import dataclasses
import time
from collections.abc import Callable, Iterator, Mapping, Sequence
from contextvars import ContextVar
from typing import Any, NamedTuple, TypeVar

__all__ = [
    "FIRST_FEASIBLE_LIMIT",
    "DisruptionReport",
    "check_parameters",
    "compile_references",
    "disruption_report",
    "solve_clock",
    "solve_in_place",
    "solver_config",
    "stamp_start",
]

#: When the ``solve()`` / ``solve_request()`` call in progress began (`time.monotonic`),
#: or None outside one. Per thread and task, so concurrent solves keep their own.
_call_started: ContextVar[float | None] = ContextVar("optimaru_call_started", default=None)


@contextlib.contextmanager
def solve_clock(started: float | None = None) -> Iterator[None]:
    """Count the time limit of the solve inside from now (or from ``started``, a `time.monotonic` reading).

    An inner call keeps the outer one's start: a ``solve_request()`` that calls ``solve()``
    is one solve, timed from the request.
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

    Outside a call (`solve_clock`) ``cfg`` is left as it is, and its time limit counts from
    the start of the engine's search, as for a compiled ``Solver(cfg).solve(problem)``. The
    engine reads its own clock, so the start goes over as the engine's clock now less the
    time the call has taken so far.
    """
    started = _call_started.get()
    if started is None or not hasattr(cfg, "_set_started_at_ns"):
        return cfg
    elapsed_ns = int((time.monotonic() - started) * 1e9)
    cfg._set_started_at_ns(type(cfg)._clock_ns() - elapsed_ns)
    return cfg


#: The name of the disruption constraint, the same in every use case.
DISRUPTION = "disruption_cost"

_Config = TypeVar("_Config")

#: ``stop.target_score`` for "stop at the first feasible solution" on a (hard, soft) score:
#: hard 0, and no floor on soft. A use case with more score levels has its own.
FIRST_FEASIBLE_LIMIT: tuple[float, ...] = (0, float("-inf"))


def solver_config(
    config_type: Callable[[], _Config],
    config: _Config | None = None,
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best: Callable[..., Any] | None = None,
    first_feasible_limit: tuple[float, ...] = FIRST_FEASIBLE_LIMIT,
) -> _Config:
    """The ``SolverConfig`` of one ``solve()`` call: ``config`` with the keyword arguments applied.

    ``config`` is the caller's base settings. It is copied, so the overrides never leak
    into it; ``None`` starts from ``config_type()``, the engine defaults. A keyword left
    at its default keeps the base setting:

    - ``time_limit_seconds`` sets ``stop.time_limit_seconds``;
    - ``random_seed`` and ``parallel_solver_count`` set the fields of the same name;
    - ``stop_at_first_feasible`` sets ``stop.target_score`` to ``first_feasible_limit``.
      The default is hard 0 with no floor on soft, for a (hard, soft) score; a use case
      with more score levels passes its own;
    - ``full_assert`` turns ``full_assert`` on (it never turns it off);
    - ``on_new_best`` sets the callback.
    """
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
    """Solve the compiled ``problem`` in place: the default constraints, or the picked ones.

    ``solver`` is the use case's ``Solver(config)``. ``constraints`` is a selection (see
    the use case's ``constraints`` module); ``None`` keeps the default constraints on the
    solver's default path.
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

    ``uses`` is the use case's ``models.parameter_uses(model)``, ``get_constraints`` its
    ``constraints.get_constraints`` (the effective selection: the defaults when None), and
    ``check_picks(picks)`` scores the picks once with its ``constraint_costs``, so a pick the
    engine refuses is reported as itself first (`optimaru._constraint.require_costs`).
    ``constraints`` is read once, into a list, which the caller passes on in its place: a
    generator would be used up by the check. ``reference(plan)``, where given, compiles the
    reference plan of a ``DisruptionCost`` pick first (`compile_references`)."""
    from ._constraint import require_costs

    constraints = None if constraints is None else list(constraints)
    if reference is not None:
        constraints = compile_references(constraints, reference)
    require_costs(
        uses,
        get_constraints(constraints),
        check_picks=None if check_picks is None else (lambda: check_picks(constraints)),
    )
    return constraints


# ---------------------------------------------------------------------------
# Minimal-disruption replanning: the reference plan of a DisruptionCost pick
# ---------------------------------------------------------------------------


def _is_plan(value: Any) -> bool:
    """A reference given in the use case's own model: a pydantic model or its JSON dict."""
    return isinstance(value, Mapping) or callable(getattr(value, "model_dump", None))


def compile_references(constraints: Any, compile: Callable[[Any], Any]) -> list | None:
    """``constraints`` with the reference of every ``DisruptionCost`` pick compiled.

    A reference given as a solved model or its dict becomes ``compile(reference)``: the
    compiled problem holding that plan on the problem's own entities and elements, which
    the use case builds with its ``with_initial_solution`` (matched by id). A compiled
    reference, or plain values, is left as it is, and so is every other pick. Returns a new
    list (None stays None); the picks given are not changed."""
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

    ``changed`` counts the entities (elements, on lists) the reference places whose value
    (list) differs in the plan: what ``DisruptionCost`` charges 1 for. ``by_unit`` splits
    it by where they were in the reference (the bin, employee, slot, vehicle, ... they
    left), only the units that lost one. ``reordered`` (lists only, None otherwise) counts
    the elements whose predecessor differs: what ``predecessor_weight`` prices.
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

    ``constraint_costs`` is the use case's (``constraint_costs(problem, picks)``) and
    ``spec_type`` its ``DisruptionCost``: the report is the constraint's own per-unit raw
    cost, so it counts exactly what a solve weighs. ``units`` names the units in their
    engine order (the values, or the lists); None keys ``by_unit`` by index."""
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
