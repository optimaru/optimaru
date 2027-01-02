"""Type stubs of the knapsack C++ solver.

The problem object holds the solution: each item's `selected` (1 = selected, 0 = not, -1 = undecided, counted as
not selected).
"""

from collections.abc import Callable, Iterable
from typing import Any

from .. import _settings
from .._settings import ConstraintInfo as ConstraintInfo

class Score:
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Resource:
    """An extra capacity."""

    def __init__(self, id: str, capacity: int) -> None: ...
    id: str
    capacity: int

class Item:
    def __init__(
        self,
        id: str,
        weight: int,
        value: int,
        resource_usage: dict[str, int] = ...,
        required_items: list[int] = ...,
        selected: int = 0,
    ) -> None: ...
    id: str
    weight: int
    value: int
    resource_usage: dict[str, int]
    """Usage per resource id; ids without a declared Resource are ignored."""
    required_items: list[int]
    """Indices of the items that must be selected with this one. A repeat counts again; an item that requires
    itself never counts.
    """
    selected: int
    """The decision: 1 = selected, 0 = not, -1 = undecided."""
    def is_selected(self) -> bool: ...

class SelectionGroup:
    """Between min_selected and max_selected of `items` must be selected."""

    def __init__(self, id: str, items: list[int], min_selected: int = 0, max_selected: int | None = None) -> None: ...
    id: str
    items: list[int]
    min_selected: int
    max_selected: int | None
    """None = the group size."""

class KnapsackProblem:
    """The problem and its solution. Element access of the lists returns copies; write many items with
    set_assignment.
    """

    def __init__(
        self,
        capacity: int,
        items: list[Item],
        resources: list[Resource] = ...,
        mandatory_items: list[int] = ...,
        forbidden_items: list[int] = ...,
        selection_groups: list[SelectionGroup] = ...,
        warm_start: bool = False,
    ) -> None: ...
    capacity: int
    items: list[Item]
    resources: list[Resource]
    """In the order of the model's resource_capacities."""
    mandatory_items: list[int]
    forbidden_items: list[int]
    selection_groups: list[SelectionGroup]
    warm_start: bool
    """Start the next solve from the current selection; undecided items are placed by the construction. Every solve
    resets it to False.
    """
    @property
    def score(self) -> Score: ...
    def item_count(self) -> int: ...
    def total_weight(self) -> int:
        """Weight of the selected items."""
    def total_value(self) -> int:
        """Value of the selected items."""
    def assignment(self) -> list[int]:
        """The current value per item (1, 0 or -1)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write every item's value (-1, 0 or 1)."""

def calculate_score(problem: KnapsackProblem) -> Score:
    """The score at the default constraints, also stored in problem.score. Raises ValueError on an invalid problem."""

def greedy_selection(problem: KnapsackProblem, fixed: list[int]) -> list[bool]:
    """The construction: items by descending value / weight (ties in item order) while the weight fits the
    capacity. `fixed` has one entry per item: 0 or 1 is kept, -1 is decided here.
    """

class SolverConfig:
    """The solver settings, by stage of the solve. Read and write one as ``config.<group>.<name>``, or give whole
    groups when making it: ``SolverConfig(stop={"time_limit_seconds": 10})``. See `optimaru._config`.
    """

    def __init__(
        self,
        *,
        construction: dict[str, object] | None = None,
        stop: dict[str, object] | None = None,
        perturbation: dict[str, object] | None = None,
        strategies: dict[str, object] | None = None,
        custom_moves: dict[str, object] | None = None,
        moves: dict[str, object] | None = None,
        selection: dict[str, object] | None = None,
        acceptance: dict[str, object] | None = None,
        ruin_recreate: dict[str, object] | None = None,
        run: dict[str, object] | None = None,
    ) -> None: ...
    GROUPS: tuple[str, ...]
    def to_dict(self) -> dict[str, dict[str, object]]:
        """Every setting by group and name: the shape of a request's ``solver_parameters``."""
        ...

    class Construction(_settings.Construction):
        """``config.construction``: The first solution s0."""

    construction: Construction
    """The first solution s0."""

    class Stop(_settings.Stop):
        """``config.stop``: When the search stops: the first limit reached."""

        target_score: tuple[int, float]
        """(hard, soft): stop once the best score reaches this. (0, -inf) stops at the first feasible solution."""

    stop: Stop
    """When the search stops: the first limit reached."""

    class Perturbation(_settings.Perturbation):
        """``config.perturbation``: When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    perturbation: Perturbation
    """When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    class Strategies:
        """``config.strategies``: A step's move: built-in strategies, each with its weight as its share of steps."""

        ruin_recreate_weight: float
        """Ruin and recreate as an ordinary move, judged by the acceptance rule (0.05). 0 = off."""
        ruin_recreate_max_ruin: int
        descent_weight: float
        """Weight of the best-improvement descent. 0 = off."""

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves(_settings.CustomMoves):
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        # Written by scripts/catalog.py from cpp/*/move/custom/:
        core_repack: bool
        """CoreRepackMove: select anew, by dynamic programming over the weight, the best items of a window around the
        break item of the value / weight order. It finds the exchanges at the capacity that no flip or swap reaches,
        and looks at the capacity only.
        """
        # End of scripts/catalog.py

    custom_moves: CustomMoves
    """A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

    class Moves:
        """``config.moves``: A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

        change_weight: float
        """A change move flips one item."""
        swap_weight: float
        """A swap move trades a selected item for an unselected one."""

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        nearby_probability: float
        """The probability that a swap draws its partner among items of similar weight instead of among all. 0 =
        off.
        """
        nearby_size: int

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = auto: clamp(8 * item count, 400, 3200), ending on a descent over the last tenth of the limit (a
        length you set does not). A stalled search restarts with twice the length while the next stage fits in
        the budget, unless the solve starts from a given solution.
        """

    acceptance: Acceptance
    """Whether the candidate becomes the current solution."""

    class RuinRecreate(_settings.RuinRecreate):
        """``config.ruin_recreate``: The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

    ruin_recreate: RuinRecreate
    """The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

    class Run(_settings.Run):
        """``config.run``: Seeds, parallel starts and debugging aids."""

        on_new_best: Callable[[int, Score], None] | None
        """Called with (step, score) on every new best solution."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Greedy construction, then late acceptance with ruin and recreate and CoreRepackMove. Solves in place: sets
    item.selected and problem.score and resets warm_start to False.
    """

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, problem: KnapsackProblem) -> None: ...
    def solve_with_constraints(self, problem: KnapsackProblem, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see optimaru.knapsack.constraints), None = the
        defaults. There is no medium level: level="medium" raises ValueError.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(problem: KnapsackProblem, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [total], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool,
    "level": "hard" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}.

    "costs" has one total: every knapsack constraint is global.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.knapsack.constraints.score()` turns it into a
    score.
    """

def recommend_placements(
    problem: KnapsackProblem, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for an item id, best first: "value" (True = selected), "score", "score_change" and
    "constraints". Read-only.
    """

def explain_placements(problem: KnapsackProblem, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """For each placed one, the score at its best other value ("alternative"), by constraint. For each unplaced
    one, its best place and "blocked_by". Read-only.
    """

def constraint_info() -> list[ConstraintInfo]:
    """The constraint catalog, in list_constraints() order. The last row, disruption_cost, is in no default set: it
    needs a reference plan.
    """
