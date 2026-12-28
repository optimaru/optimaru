"""Type stubs of the bin-packing C++ solver.

The problem object holds the solution: each item's `bin`, a 0-based index into the n identical bins (-1 =
unassigned).
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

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

    class Construction:
        """``config.construction``: The first solution s0."""

        portfolio: str
        """The construction portfolio: "off" (default), "rotate" (start i of a multi-start run uses construction i
        mod n) or "best" (every start runs every registered construction and keeps the best). Under a portfolio
        a construction stops at the time limit, which may leave elements unassigned or hard constraints broken.
        See docs/build-extensions.md, "Constructions of your own".
        """
        portfolio_seconds: float
        """"best": the wall time all constructions of a start may take together; 0 = a tenth of the time limit.
        "best" is not reproducible for a seed, "rotate" is (while the construction finishes within the time
        limit).
        """

    construction: Construction
    """The first solution s0."""

    class Stop:
        """``config.stop``: When the search stops: the first limit reached."""

        time_limit_seconds: float
        """Wall-clock budget (30 s). 0 returns the construction (or a complete warm start) unchanged."""
        unimproved_time_limit_seconds: float
        step_limit: int
        unimproved_step_limit: int
        target_score: tuple[int, float]
        """(hard, soft): stop once the best score reaches this. (0, -inf) stops at the first feasible solution."""

    stop: Stop
    """When the search stops: the first limit reached."""

    class Perturbation:
        """``config.perturbation``: When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

        enabled: bool
        unimproved_steps: int
        min_ruin_fraction: float
        max_ruin_fraction: float
        max_ruin_count: int
        polish_steps: int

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

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        share: float
        """The share of the steps left by the built-in strategies that EmptyBinMove, RepackMove, TradeMove,
        SeparateMove and the small moves divide equally (1 = all of them).
        """
        empty_bin: bool
        """EmptyBinMove: move every item of one light bin into the other bins in a single step. Checks the capacity
        only.
        """
        empty_bin_candidates: int
        """EmptyBinMove and RepackMove empty one of this many lightest bins (1 = always the lightest); TradeMove
        takes its first bin from them every second time.
        """
        repack: bool
        """RepackMove: empty a light bin together with 1 to repack_partner_bins other light bins and put their
        items back best fit decreasing, without a new capacity, colour or conflict violation. It closes bins on
        instances with colours or conflicts.
        """
        repack_partner_bins: int
        """Most partner bins RepackMove empties with its source (2; 0 = the source alone). ValueError below 0."""
        trade: bool
        """TradeMove: trade up to two items of one bin for up to two of another so that the fuller bin gets fuller,
        or, when no trade does that, so that both keep their loads with other items. It works towards closing a
        bin while the number of bins stands still.
        """
        separate: bool
        """SeparateMove (off by default): take one item out of a bin that holds another of its colour or a conflict
        partner, and put it into the fullest bin that has room and no clash, or an empty one.
        """
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
        docs/move-libraries.md.
        """
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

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

    class RuinRecreate:
        """``config.ruin_recreate``: The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

        operator_decay: float
        rewards: list[float]

    ruin_recreate: RuinRecreate
    """The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

    class Run:
        """``config.run``: Seeds, parallel starts and debugging aids."""

        random_seed: int
        parallel_solver_count: int
        """Independent starts (threads), seed + i each; the best wins."""
        full_assert: bool
        on_new_best: Callable[[int, Score], None] | None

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

class ConstraintInfo(NamedTuple):
    """One row of the constraint catalog."""

    name: str
    default_level: Literal["hard", "medium", "soft"]
    default_weight: float
    level_flippable: bool
    reward: bool
    default_enabled: bool

def constraint_info() -> list[ConstraintInfo]:
    """The constraint catalog, in list_constraints() order. The last row, disruption_cost, is in no default set: it
    needs a reference plan.
    """
