"""Type stubs of the bin-packing C++ solver.

The problem object holds the solution: each item's `bin`, a 0-based index into the n identical bins (-1 =
unassigned).
"""

from collections.abc import Callable, Iterable
from typing import Any

from .. import _settings
from .._settings import ConstraintInfo as ConstraintInfo

class Score:
    def __init__(self, hard: int = 0, soft: float = 0.0) -> None: ...
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""
    def __eq__(self, other: object) -> bool: ...
    def __ne__(self, other: object) -> bool: ...
    def __lt__(self, other: Score) -> bool: ...
    def __le__(self, other: Score) -> bool: ...
    def __gt__(self, other: Score) -> bool: ...
    def __ge__(self, other: Score) -> bool: ...
    def __hash__(self) -> int: ...

class Item:
    def __init__(self, id: str, weight: int, bin: int = -1, color: str | None = None) -> None: ...
    id: str
    weight: int
    bin: int
    """The decision: a bin index, 0..item count - 1; -1 = unassigned."""
    color: str | None
    def is_assigned(self) -> bool: ...

class BinPackingProblem:
    """The problem and its solution. Element access of `items` returns copies; write bins with set_assignment."""

    def __init__(
        self,
        bin_capacity: int,
        items: list[Item],
        conflicts: list[tuple[str, str]] = ...,
        warm_start: bool = False,
    ) -> None: ...
    bin_capacity: int
    items: list[Item]
    conflicts: list[tuple[str, str]]
    warm_start: bool
    """Start the next solve from the items' bins; items at -1 are placed by the construction. Every solve resets it
    to False.
    """
    @property
    def score(self) -> Score: ...
    def item_count(self) -> int: ...
    def bins_used(self) -> int:
        """The number of bins with at least one item."""
    def bin_loads(self) -> list[int]:
        """The load of every bin 0..max bin, [] when nothing is assigned."""
    def assignment(self) -> list[int]:
        """The current bin per item (-1 = unassigned)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write every item's bin. The range is checked when the problem is scored or solved."""

def calculate_score(problem: BinPackingProblem, constraints: Iterable[Any] | None = ...) -> Score:
    """The score by a full recompute, also stored in problem.score. None scores the default constraints, a list
    exactly its picks (see optimaru.bin_packing.constraints).

    Raises ValueError for a bin_capacity <= 0, a repeated id, a weight <= 0, a bad conflict or a bin outside
    -1..item count - 1.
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
        """Ruin and recreate as an ordinary move, judged by the acceptance rule. 0 = off."""
        ruin_recreate_max_ruin: int
        descent_weight: float
        """Weight of the best-improvement descent. 0 = off."""

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves(_settings.CustomMoves):
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        share: float
        """The share of the steps left by the built-in strategies that the use case's own moves that are on and
        the small moves divide equally (1 = all of them).
        """
        # Written by scripts/catalog.py from cpp/*/move/custom/:
        empty_bin: bool
        """EmptyBinMove: move every item of one light bin into the other bins in a single step. Checks the capacity
        only.
        """
        repack: bool
        """RepackMove: empty a light bin together with 1 to repack_partner_bins other light bins and put their items
        back best fit decreasing, without a new capacity, colour or conflict violation. It closes bins on instances
        with colours or conflicts.
        """
        separate: bool
        """SeparateMove: take one item out of a bin that holds another of its colour or a conflict partner, and put it
        into the fullest bin that takes it without a clash, or an empty one. Off by default.
        """
        trade: bool
        """TradeMove: trade up to two items of one bin for up to two of another so that the fuller bin gets fuller, or,
        when no trade does that, so that both keep their loads with other items. It works towards closing a bin while
        the number of bins stands still.
        """
        # End of scripts/catalog.py
        empty_bin_candidates: int
        """EmptyBinMove and RepackMove empty one of this many lightest bins (1 = always the lightest); TradeMove
        takes its first bin from them every second time.
        """
        repack_partner_bins: int
        """Most partner bins RepackMove empties with its source (2; 0 = the source alone). ValueError below 0."""

    custom_moves: CustomMoves
    """A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

    class Moves:
        """``config.moves``: A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

        change_weight: float
        swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        value_recommender_probability: float
        """The probability that a change move draws the new bin as the bin of a random other item instead of
        uniformly over all n bins.
        """

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = auto: clamp(8 * item count, 400, 3200)."""
        fill_tie_break: bool
        """A step that keeps the score is taken when it does not lower the sum of the squared bin loads, and
        otherwise one time in eight. False: every such step is taken, as plain late acceptance does.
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
    """Best-fit decreasing, then late acceptance with ruin and recreate and the bin moves. Solves in place: sets
    item.bin and problem.score and resets warm_start to False.
    """

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, problem: BinPackingProblem) -> None: ...
    def solve_with_constraints(self, problem: BinPackingProblem, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see `optimaru.bin_packing.constraints`), None = the
        defaults.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(problem: BinPackingProblem, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}.

    "costs" has one entry per bin (0 .. item count - 1, empty bins too), or one total for used_bins_cost.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.bin_packing.constraints.score()` turns it into
    a score. Raises ValueError like calculate_score.
    """

def recommend_placements(
    problem: BinPackingProblem, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for an item id, best first: "value" (a bin index), "score", "score_change" and
    "constraints". Read-only.
    """

def explain_placements(problem: BinPackingProblem, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """For each placed one, the score at its best other value ("alternative"), by constraint. For each unplaced
    one, its best place and "blocked_by". Read-only.
    """

def constraint_info() -> list[ConstraintInfo]:
    """The constraint catalog, in list_constraints() order. The last row, disruption_cost, is in no default set: it
    needs a reference plan.
    """
