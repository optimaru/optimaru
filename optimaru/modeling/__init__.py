"""Generic modeling: a problem of your own, defined in Python, solved by the engine.

The use cases (`optimaru.vehicle_routing`, `optimaru.knapsack`, ...) each have a
C++ model of their own. This package lets you describe a new problem without
writing one: declare the decision variables, write the constraints as Python
functions, and solve with the same engine (construction, the move mix, the
strategies, ruin & recreate, the acceptors, the limits and the score levels)::

    from optimaru import modeling as om

    weights, values, capacity = [4, 3, 5, 2], [10, 7, 12, 3], 8
    model = om.AssignmentModel(entities=4, values=2)   # item -> 0 (out) or 1 (in)

    @model.constraint(level="hard")
    def capacity_cost(value, items):                     # one unit: the items with this value
        return max(0, sum(weights[i] for i in items) - capacity) if value == 1 else 0

    @model.constraint(level="soft")
    def value_cost(value, items):                        # a negative cost is a reward
        return -sum(values[i] for i in items) if value == 1 else 0

    solution = om.solve(model, time_limit_seconds=1, random_seed=0)
    solution.values, solution.score                      # [0, 1, 1, 0], Score(hard=0, medium=0.0, soft=19.0)

Two shapes of decision, one per model (the engine's two shapes):

- `AssignmentModel(entities, values)`: every entity takes one value of
  ``range(values)`` (a shift, a machine, a bin); with ``allow_unassigned=True`` an
  entity may also have none.
- `ListModel(lists, elements)`: every element goes, in order, into one of the
  lists (a route, a machine's sequence); with ``allow_unassigned=True`` an element
  may also be left out.

A model holds one shape: a problem that needs both is not covered yet.

Constraints, by how the engine evaluates them (the performance tiers):

- a unit constraint, ``fn(unit, members) -> cost`` (the default ``scope="unit"``): the
  cost of one value and the entities that have it, or of one list and its elements in
  order. The engine keeps the cost per unit and re-asks only the units a move touched
  (one or two per move), so a step costs a few Python calls whatever the size;
- a global constraint, ``fn(solution) -> cost`` (``scope="global"``): the whole
  solution, the values per entity or the lists. Asked again after every change: use
  it for what does not split per unit (a balance between units, a count over all);
- a scenario constraint: either kind with a ``risk`` measure. It is evaluated once per
  scenario of the model (``scenarios=``, any Python objects: sampled travel times,
  demands, ...), ``fn(unit, members, scenario)`` or ``fn(solution, scenario)``, summed
  per scenario, and the totals turned into one number by `expected`, `quantile`,
  `cvar` or `worst_case`. ``batch=True`` hands the function no scenario and expects one
  cost per scenario back (vectorize with numpy).

A cost is a number: positive is a penalty, negative a reward (soft or medium only),
weighted by ``weight`` on its ``level`` (hard dominates medium, medium dominates
soft).

The functions are written in Python and need not run in it: where there is a C++ compiler,
`solve` translates them to C++, compares each copy with its function and has the engine
call the copy, 14 to 27 times as fast on the models of the guide. What cannot be
translated runs in Python as it is, with a warning that names the line; `compile_report`
says how every function runs, and `build_costs` compiles one that you write in C++
yourself. The guide is docs/modeling.md.

`solve`, `calculate_score` and `constraint_costs` are the entry points every use case
has; `SolverConfig` has the engine's settings by group. A model solves on this
machine only: its constraints are Python functions, which the optimaru API cannot run
(with an API key set, `solve` refuses the model). In Python they run one at a time, so
several parallel starts need a compiled copy of every one.
"""

from __future__ import annotations

import math
from collections.abc import Callable, Iterable, Mapping, Sequence
from dataclasses import dataclass, field
from types import MappingProxyType
from typing import Any, NamedTuple

from .. import _api
from .._config import grouped as _grouped
from .._solve import solve_clock, solver_config
from ._compiled import CompiledFunction, CompileReport, NotCompiledWarning, compile_model, confirm, prepare
from ._cost_library import CostLibrary, build_costs, load_costs
from ._engine import AcceptorType, SolverConfig
from ._engine import costs_assignment as _costs_assignment
from ._engine import costs_lists as _costs_lists
from ._engine import score_assignment as _score_assignment
from ._engine import score_lists as _score_lists
from ._engine import solve_assignment as _solve_assignment
from ._engine import solve_lists as _solve_lists
from ._native_cost import NativeCost, checked_native

# The settings by stage of the solve (optimaru._config): config.stop, config.moves, ...
SolverConfig = _grouped(SolverConfig, module=__name__)

__all__ = [
    "AcceptorType",
    "AssignmentModel",
    "CompileReport",
    "CompiledFunction",
    "Constraint",
    "CostLibrary",
    "ListModel",
    "Model",
    "NativeCost",
    "NotCompiledWarning",
    "Risk",
    "Score",
    "Solution",
    "SolverConfig",
    "build_costs",
    "calculate_score",
    "compile_report",
    "constraint_costs",
    "cvar",
    "expected",
    "load_costs",
    "quantile",
    "risk_value",
    "solve",
    "worst_case",
]

#: The score levels, highest first.
LEVELS = ("hard", "medium", "soft")
#: The name of the built-in penalty for what is left unassigned (``allow_unassigned=True``).
UNASSIGNED = "unassigned"


class Score(NamedTuple):
    """A solution's score: three levels, higher is better, compared hard first.

    Every level is minus the weighted costs on it: ``hard`` is a whole number (0 = feasible),
    ``medium`` and ``soft`` are floats. During the search the engine folds medium into soft
    as ``medium * 10**9 + soft``, so a medium unit outweighs any soft total below 10^9.
    """

    hard: int
    medium: float
    soft: float

    @property
    def feasible(self) -> bool:
        """No hard cost: ``hard == 0``."""
        return self.hard >= 0

    def __str__(self) -> str:
        return f"{self.hard}hard/{self.medium:g}medium/{self.soft:g}soft"


# ---------------------------------------------------------------------------
# Risk measures
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class Risk:
    """How a scenario constraint's per-scenario totals become one cost.

    Make one with `expected`, `quantile`, `cvar` or `worst_case`. Every scenario is
    equally likely.
    """

    kind: str
    alpha: float = 0.0

    def __post_init__(self) -> None:
        if self.kind not in ("expected", "quantile", "cvar", "worst"):
            raise ValueError(f"unknown risk measure {self.kind!r}")
        if self.kind in ("quantile", "cvar"):
            if not isinstance(self.alpha, (int, float)) or not 0.0 <= self.alpha < 1.0:
                raise ValueError(f"{self.kind} needs an alpha in [0, 1), not {self.alpha!r}")

    def __call__(self, totals: Iterable[float]) -> float:
        """The measure of ``totals``: `risk_value`."""
        return risk_value(self, totals)


def expected() -> Risk:
    """The mean over the scenarios: the expected cost."""
    return Risk("expected")


def quantile(alpha: float) -> Risk:
    """The value at risk: the smallest total with at least a share ``alpha`` of the scenarios at
    or below it (``sorted(totals)[ceil(alpha * S) - 1]``)."""
    return Risk("quantile", alpha)


def cvar(alpha: float) -> Risk:
    """The conditional value at risk: the mean of the worst ``1 - alpha`` share of the scenarios.

    A scenario on the boundary counts in part (Rockafellar and Uryasev):
    ``VaR + sum(max(0, t - VaR)) / ((1 - alpha) * S)`` with ``VaR = quantile(alpha)``.
    ``cvar(0)`` is the mean; it approaches the worst case as ``alpha`` approaches 1.
    """
    return Risk("cvar", alpha)


def worst_case() -> Risk:
    """The largest total: the cost of the worst scenario."""
    return Risk("worst")


def risk_value(risk: Risk, totals: Iterable[float]) -> float:
    """The cost `risk` gives per-scenario ``totals``: the formula the engine applies, in Python."""
    given = [float(t) for t in totals]
    if not given:
        raise ValueError("a scenario constraint needs scenarios")
    count = len(given)
    if risk.kind == "expected":
        return sum(given) / count
    values = sorted(given)
    if risk.kind == "worst":
        return values[-1]
    var = values[min(max(math.ceil(risk.alpha * count - 1e-9) - 1, 0), count - 1)]  # as risk.hpp
    if risk.kind == "quantile":
        return var
    return var + sum(max(0.0, t - var) for t in values) / ((1.0 - risk.alpha) * count)


# ---------------------------------------------------------------------------
# Models
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class Constraint:
    """One constraint of a model, as `Model.constraint` records it."""

    name: str
    fn: Callable[..., Any]
    level: str = "soft"
    weight: float = 1.0
    scope: str = "unit"
    risk: Risk | None = None
    batch: bool = False
    native: NativeCost | str | bool = "auto"
    """The native copy of ``fn``, or "auto" or False (`Model.constraint`)."""

    @property
    def per_scenario(self) -> bool:
        """Evaluated once per scenario (it has a `risk`)."""
        return self.risk is not None


def _check_count(name: str, value: Any, least: int) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or value < least:
        raise ValueError(f"{name} must be an int >= {least}, not {value!r}")
    return value


def _check_level(level: Any, what: str) -> str:
    if level not in LEVELS:
        raise ValueError(f"{what}: level must be 'hard', 'medium' or 'soft', not {level!r}")
    return level


def _check_weight(weight: Any, what: str) -> float:
    if isinstance(weight, bool) or not isinstance(weight, (int, float)) or not math.isfinite(weight) or weight < 0:
        raise ValueError(f"{what}: weight must be a finite number >= 0, not {weight!r}")
    return float(weight)


class Model:
    """What `AssignmentModel` and `ListModel` share: the constraints, the scenarios, unassigned items."""

    _units_name = "units"
    _items_name = "items"

    def __init__(
        self,
        units: int,
        items: int,
        *,
        allow_unassigned: bool = False,
        unassigned_level: str = "medium",
        unassigned_weight: float = 1.0,
        unassigned_penalties: Sequence[float] | None = None,
        scenarios: Iterable[Any] | None = None,
        distance: Callable[[int, int], float] | None = None,
        native_distance: Any = "auto",
    ) -> None:
        self.units = _check_count(self._units_name, units, 1)
        self.items = _check_count(self._items_name, items, 0)
        self.allow_unassigned = bool(allow_unassigned)
        self.unassigned_level = _check_level(unassigned_level, UNASSIGNED)
        self.unassigned_weight = _check_weight(unassigned_weight, UNASSIGNED)
        if unassigned_penalties is None:
            penalties = [1.0] * self.items
        else:
            penalties = [float(p) for p in unassigned_penalties]
            if len(penalties) != self.items or not all(math.isfinite(p) and p >= 0 for p in penalties):
                raise ValueError(f"unassigned_penalties must hold {self.items} finite numbers >= 0")
        self.unassigned_penalties = penalties
        if self.unassigned_level == "hard" and any(v != int(v) for v in (self.unassigned_weight, *penalties)):
            raise ValueError("a hard unassigned penalty needs a whole-number weight and penalties")
        #: The scenarios a constraint with a risk measure is evaluated on, in order.
        self.scenarios: list[Any] = [] if scenarios is None else list(scenarios)
        if distance is not None and not callable(distance):
            raise TypeError("distance must be a function (a, b) -> float")
        #: ``distance(a, b)`` between two items, or None: with one, moves prefer near items.
        self.distance = distance
        #: The compiled copy of ``distance``, as ``native=`` of `constraint` gives one of a cost:
        #: ``double distance(int a, int b, const void* data)``.
        self.native_distance = checked_native(native_distance, "native_distance")
        self.constraints: list[Constraint] = []

    def constraint(
        self,
        fn: Callable[..., Any] | None = None,
        *,
        name: str | None = None,
        level: str = "soft",
        weight: float = 1.0,
        scope: str = "unit",
        risk: Risk | None = None,
        batch: bool = False,
        native: Any = "auto",
    ) -> Any:
        """Add a constraint; usable as a decorator (with or without arguments) or called with ``fn``.

        - ``scope="unit"``: ``fn(unit, members)``, the cost of one unit (a value and the
          entities that have it, or a list and its elements in order). Called only for the
          units a move touched.
        - ``scope="global"``: ``fn(solution)``, the cost of the whole solution (the values per
          entity, None = unassigned, or the lists). Called after every change: slower.
        - ``risk``: evaluate per scenario (``fn(unit, members, scenario)`` or
          ``fn(solution, scenario)``) and aggregate with this measure (`expected`,
          `quantile`, `cvar`, `worst_case`). With ``batch=True`` the function takes no
          scenario and returns one cost per scenario, in the model's order.
        - ``native``: a compiled copy of ``fn``, a `NativeCost` or a ctypes function, which the
          engine calls in its place, without the GIL and from several threads at once:
          ``double cost(int unit, const int* members, int count, int scenario, const void* data)``,
          or for a global constraint
          ``double cost(const int* members, const int* starts, int count, int scenario, const void* data)``,
          with the values of the ``count`` entities (-1 = None; ``starts`` is null), or list ``l`` of
          ``count`` at ``members[starts[l]]`` to ``members[starts[l + 1] - 1]``. ``scenario`` is the
          scenario's number, 0 without a risk. ``fn`` stays the reference: it is asked wherever the
          copy returns NaN, an infinite cost or a negative one on the hard level. Without a copy
          ("auto", the default, or False) the engine calls ``fn``. Not with ``batch=True``.

        ``name`` defaults to the function's name and must be unique in the model. A cost is
        a finite number, positive a penalty, negative a reward (not on the hard level).
        Returns ``fn`` (so the decorated name stays the function) and records a
        `Constraint` in `constraints`.
        """

        def add(function: Callable[..., Any]) -> Callable[..., Any]:
            if not callable(function):
                raise TypeError(f"a constraint is a function, not {function!r}")
            label = name if name is not None else getattr(function, "__name__", None)
            if not isinstance(label, str) or not label:
                raise ValueError("a constraint needs a name: pass name=...")
            if label == UNASSIGNED or any(c.name == label for c in self.constraints):
                raise ValueError(f"constraint name {label!r} is taken")
            if scope not in ("unit", "global"):
                raise ValueError(f"{label}: scope must be 'unit' or 'global', not {scope!r}")
            if risk is not None and not isinstance(risk, Risk):
                raise TypeError(f"{label}: risk must be a Risk (expected(), quantile(a), cvar(a), worst_case())")
            if batch and risk is None:
                raise ValueError(f"{label}: batch=True is for a scenario constraint (give it a risk)")
            copy = checked_native(native, label)
            if batch and isinstance(copy, NativeCost):
                raise ValueError(f"{label}: a batch=True function has no compiled copy (native=)")
            checked = _check_weight(weight, label)
            if _check_level(level, label) == "hard" and checked != int(checked):
                raise ValueError(f"{label}: a hard weight must be a whole number, not {weight!r}")
            self.constraints.append(
                Constraint(
                    name=label,
                    fn=function,
                    level=level,
                    weight=checked,
                    scope=scope,
                    risk=risk,
                    batch=bool(batch),
                    native=copy,
                )
            )
            return function

        return add if fn is None else add(fn)

    add_constraint = constraint

    # -- what the engine is handed -------------------------------------------------

    def _spec(self, copies: Mapping[str, NativeCost] = MappingProxyType({})) -> dict[str, Any]:
        """The model; ``copies``: what the engine calls in place of the functions of these names."""
        if any(c.risk is not None for c in self.constraints) and not self.scenarios:
            raise ValueError("the model has a scenario constraint (one with a risk) but no scenarios")
        return {
            "shape": self._shape,
            "units": self.units,
            "items": self.items,
            "allow_unassigned": self.allow_unassigned,
            "unassigned_weight": self.unassigned_weight,
            "unassigned_level": self.unassigned_level,
            "unassigned_penalties": self.unassigned_penalties,
            "scenarios": self.scenarios,
            "distance": self.distance,
            "native_distance": copies.get("distance="),
            "constraints": [
                {
                    "name": c.name,
                    "fn": c.fn,
                    "native": copies.get(c.name),
                    "level": c.level,
                    "weight": c.weight,
                    "scope": c.scope,
                    "scenarios": c.risk is not None,
                    "batch": c.batch,
                    "risk": "expected" if c.risk is None else c.risk.kind,
                    "alpha": 0.0 if c.risk is None else float(c.risk.alpha),
                }
                for c in self.constraints
            ],
        }

    _shape = ""


class AssignmentModel(Model):
    """Every entity takes one value of ``range(values)``; with ``allow_unassigned`` it may have none.

    A unit is a value: a unit constraint gets ``(value, entities)``, the entities that have
    that value (in no particular order). A global one gets the value of every entity
    (None = unassigned). ``pinned`` entities keep the value the initial solution gives them.
    An unassigned entity costs ``unassigned_penalties[entity]`` (1 each by default) times
    ``unassigned_weight`` on ``unassigned_level`` (medium by default).
    """

    _shape = "assignment"
    _units_name = "values"
    _items_name = "entities"

    def __init__(self, entities: int, values: int, *, pinned: Iterable[int] = (), **options: Any) -> None:
        super().__init__(values, entities, **options)
        self.pinned = sorted(set(pinned))
        if any(not isinstance(e, int) or not 0 <= e < self.items for e in self.pinned):
            raise ValueError(f"pinned entities must be in range({self.items})")

    @property
    def entities(self) -> int:
        return self.items

    @property
    def values(self) -> int:
        return self.units


class ListModel(Model):
    """Every element goes, in order, into one of ``lists`` lists; with ``allow_unassigned`` into none.

    A unit is a list: a unit constraint gets ``(list, elements)``, the list's elements in
    order. A global one gets every list. An element left out costs
    ``unassigned_penalties[element]`` (1 each by default) times ``unassigned_weight`` on
    ``unassigned_level`` (medium by default).
    """

    _shape = "lists"
    _units_name = "lists"
    _items_name = "elements"

    def __init__(self, lists: int, elements: int, **options: Any) -> None:
        super().__init__(lists, elements, **options)

    @property
    def elements(self) -> int:
        return self.items

    @property
    def list_count(self) -> int:
        return self.units


@dataclass
class Solution:
    """A solution of a model, and its score.

    ``values`` (an `AssignmentModel`: one value per entity, None = unassigned) or ``lists``
    (a `ListModel`: the elements of each list, in order); ``unassigned`` lists the entities
    or elements left out.
    """

    score: Score
    values: list[int | None] | None = None
    lists: list[list[int]] | None = None
    unassigned: list[int] = field(default_factory=list)


# ---------------------------------------------------------------------------
# Solutions in and out
# ---------------------------------------------------------------------------


def _check_model(model: Any) -> Model:
    if not isinstance(model, (AssignmentModel, ListModel)):
        raise TypeError(f"model must be an AssignmentModel or a ListModel, not {type(model).__name__}")
    return model


def _assignment_values(model: AssignmentModel, solution: Any, *, complete: bool) -> list[int]:
    """The engine's values: -1 = not placed, the model's value count = "none"."""
    given = solution.values if isinstance(solution, Solution) else solution
    if isinstance(given, Mapping):
        given = [given.get(e) for e in range(model.items)]
    given = list(given)
    if len(given) != model.items:
        raise ValueError(f"a solution has one value per entity ({model.items}), not {len(given)}")
    out = []
    for entity, value in enumerate(given):
        if value is None:
            if complete and not model.allow_unassigned:
                raise ValueError(f"entity {entity} has no value (the model does not allow unassigned entities)")
            out.append(model.units if complete else -1)
        elif isinstance(value, bool) or not isinstance(value, int) or not 0 <= value < model.units:
            raise ValueError(f"entity {entity}: value must be None or in range({model.units}), not {value!r}")
        else:
            out.append(value)
    return out


def _list_lists(model: ListModel, solution: Any, *, complete: bool) -> list[list[int]]:
    """The engine's lists: the model's, then the pool when unassigned elements are allowed."""
    given = solution.lists if isinstance(solution, Solution) else solution
    lists = [list(route) for route in given]
    if len(lists) != model.units:
        raise ValueError(f"a solution has {model.units} lists, not {len(lists)}")
    seen = set()
    for route in lists:
        for element in route:
            if isinstance(element, bool) or not isinstance(element, int) or not 0 <= element < model.items:
                raise ValueError(f"list element {element!r} is not in range({model.items})")
            if element in seen:
                raise ValueError(f"element {element} is in more than one place")
            seen.add(element)
    missing = [e for e in range(model.items) if e not in seen]
    if complete and missing and not model.allow_unassigned:
        raise ValueError(f"elements {missing} are in no list (the model does not allow unassigned elements)")
    if model.allow_unassigned:
        lists.append(missing if complete else [])
    return lists


def _solution(model: Model, decided: Any, score: tuple) -> Solution:
    result = Score(int(score[0]), float(score[1]), float(score[2]))
    if isinstance(model, AssignmentModel):
        values = [None if v < 0 or v == model.units else v for v in decided]
        return Solution(result, values=values, unassigned=[e for e, v in enumerate(values) if v is None])
    lists = [list(route) for route in decided[: model.units]]
    placed = {e for route in lists for e in route}
    return Solution(result, lists=lists, unassigned=[e for e in range(model.items) if e not in placed])


# ---------------------------------------------------------------------------
# Entry points
# ---------------------------------------------------------------------------


@solve_clock()  # the time limit counts from the call (optimaru._solve)
def solve(
    model: AssignmentModel | ListModel,
    *,
    time_limit_seconds: float | None = None,
    random_seed: int | None = None,
    parallel_solver_count: int | None = None,
    stop_at_first_feasible: bool = False,
    full_assert: bool = False,
    on_new_best: Callable[[int, Score], Any] | None = None,
    config: SolverConfig | None = None,
    initial_solution: Any = None,
    compile: bool | None = None,
) -> Solution:
    """Solve ``model`` with the engine and return the best `Solution` found.

    The keywords are those of every use case's ``solve`` (docs/use-cases/README.md):
    ``config`` is the base settings (None = the engine defaults: a 30 s budget, ruin &
    recreate on), the keywords override it. ``on_new_best(step, score)`` gets a `Score`.
    ``parallel_solver_count`` above 1 takes a model whose constraints are all compiled, since Python
    functions run one at a time: ValueError names those that are not. With several starts only
    the first one reports to ``on_new_best``.

    ``compile`` says whether the Python functions are translated to C++ and compiled, which needs a
    C++ compiler (``$CXX``, or ``c++``) and changes no result, only the speed:

    - None, the default: when the solve is long enough to gain by it (0.3 s and 2,000 steps). It
      waits for the compiler for half of the time limit at most. What has no copy by then runs in
      Python, with a `NotCompiledWarning` at the line that stopped it.
    - True: all of them, or ValueError with the reasons. The time limit begins when they are compiled.
    - False: none. A copy given with ``native=`` is used all the same.

    A copy is compared with its Python function on units and solutions of many sizes before the
    engine gets it, and on the solution that was found. One that differs is not used, or its score
    is worked out again in Python, with a RuntimeWarning.

    ``initial_solution`` is a warm start: a `Solution`, or the values per entity (None =
    left to the construction; a mapping entity -> value works too) or the lists (an element
    in none is left to the construction). Pinned entities need a value there.

    A model solves on this machine only. With an API key set (`optimaru.use_api`) it is
    refused with ValueError: the optimaru API cannot run its Python functions.
    """
    model = _check_model(model)
    if _api._api_on():
        raise ValueError(
            "a modeling model's constraints are Python functions, which cannot be sent to the optimaru API: "
            "call optimaru.use_local() to solve it on this machine"
        )
    cfg = solver_config(
        SolverConfig,
        config,
        time_limit_seconds=time_limit_seconds,
        random_seed=random_seed,
        parallel_solver_count=parallel_solver_count,
        stop_at_first_feasible=stop_at_first_feasible,
        full_assert=full_assert,
    )
    callback = on_new_best if on_new_best is not None else cfg.run.on_new_best
    cfg.run.on_new_best = None
    report = None
    if callback is not None:

        def report(step: int, levels: tuple) -> None:
            callback(step, Score(int(levels[0]), float(levels[1]), float(levels[2])))

    assignment = isinstance(model, AssignmentModel)
    if initial_solution is not None:
        start = (_assignment_values if assignment else _list_lists)(model, initial_solution, complete=False)
    elif assignment:
        start = [-1] * model.items
    else:
        start = [[] for _ in range(model.units + (1 if model.allow_unassigned else 0))]
    if assignment and any(start[e] < 0 for e in model.pinned):
        unvalued = [e for e in model.pinned if start[e] < 0]
        raise ValueError(f"pinned entities {unvalued} need a value in the initial_solution")
    model._spec()  # a model that cannot be solved is not compiled
    copies = prepare(model, compile, cfg, None if initial_solution is None else start)
    spec = model._spec(copies.natives)
    if assignment:
        decided, score = _solve_assignment(spec, cfg, start, model.pinned, report)
    else:
        decided, score = _solve_lists(spec, cfg, start, report)
    if not confirm(model, copies, decided):
        score = (_score_assignment if assignment else _score_lists)(model._spec(), decided)
    return _solution(model, decided, score)


def compile_report(model: AssignmentModel | ListModel) -> CompileReport:
    """Compile the functions of ``model``, compare each copy with its Python function, and say how each one runs.

    `solve` does the same when it begins, with less time. ``print(om.compile_report(model))`` has a line for
    every function: ``compiled``, or why it runs in Python and the line that keeps it there. A solve later in this
    process, or in another one on this machine, finds what was compiled here.
    """
    model = _check_model(model)
    model._spec()
    return compile_model(model)


def calculate_score(model: AssignmentModel | ListModel, solution: Any) -> Score:
    """The `Score` of ``solution`` (a `Solution`, the values per entity, or the lists) on ``model``.

    None (an entity without a value) or an element in no list is unassigned: refused with
    ValueError when the model does not allow it.
    """
    model = _check_model(model)
    spec = model._spec()
    if isinstance(model, AssignmentModel):
        levels = _score_assignment(spec, _assignment_values(model, solution, complete=True))
    else:
        levels = _score_lists(spec, _list_lists(model, solution, complete=True))
    return Score(int(levels[0]), float(levels[1]), float(levels[2]))


def constraint_costs(model: AssignmentModel | ListModel, solution: Any) -> dict[str, dict[str, Any]]:
    """What every constraint costs on ``solution``, by name, in the model's order (``unassigned`` last).

    Each entry: ``level``, ``weight``, ``global`` (False for a unit constraint),
    ``costs`` (the raw costs, a hard one rounded up: one per unit for a unit constraint, the
    single value for a global or a scenario constraint, after its risk measure; the
    unassigned penalty's sum)
    and ``total`` (weighted, positive = a penalty, in units of its level: a level of the
    score is minus the sum of its totals).
    """
    model = _check_model(model)
    spec = model._spec()
    if isinstance(model, AssignmentModel):
        rows = _costs_assignment(spec, _assignment_values(model, solution, complete=True))
    else:
        rows = _costs_lists(spec, _list_lists(model, solution, complete=True))
    by_name = {row.pop("name"): row for row in rows}
    order = [c.name for c in model.constraints] + ([UNASSIGNED] if model.allow_unassigned else [])
    return {name: by_name[name] for name in order}
