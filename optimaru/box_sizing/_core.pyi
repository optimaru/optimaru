"""Type stubs of the box-sizing C++ solver.

The problem object holds the solution: each parcel's `box`, an index into `problem.boxes` (-1 = unassigned).
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Box:
    """One candidate box size. Lengths and weights are whole numbers in the caller's unit."""

    def __init__(
        self,
        id: str,
        length: int,
        width: int,
        height: int,
        max_weight: int | None = None,
        cost: float = 0.0,
        required: bool = False,
        dim_divisor: int | None = None,
    ) -> None: ...
    id: str
    length: int
    """Inner size: 1 to 2,000,000 each side."""
    width: int
    height: int
    max_weight: int | None
    """The heaviest parcel the box carries; None = no limit."""
    cost: float
    """What one box of this size costs (material, freight); >= 0."""
    required: bool
    """Already stocked and staying: it counts as in use even without a parcel."""
    dim_divisor: int | None
    """Dimensional-weight divisor (>= 1): a parcel in this box bills at least ceil(box volume / dim_divisor). None
    = it bills its own weight.
    """

class Parcel:
    """The packed content of one shipment, by its bounding size. It fits a box when its three sides, sorted, are
    each at most the box's sorted sides.
    """

    def __init__(
        self,
        id: str,
        length: int,
        width: int,
        height: int,
        weight: int = 0,
        quantity: int = 1,
        box: int = -1,
        zone: str | None = None,
    ) -> None: ...
    id: str
    length: int
    width: int
    height: int
    weight: int
    """Of one shipment."""
    quantity: int
    """How many shipments had this size; they all ship in the same box."""
    box: int
    """The decision: index into problem.boxes; -1 = unassigned."""
    zone: str | None
    """Which rate table prices it; None = the table without a zone."""
    def is_assigned(self) -> bool: ...

class RateBreak:
    """One weight break of a rate table: a shipment billed at most `max_weight` costs `price`."""

    def __init__(self, max_weight: int, price: float) -> None: ...
    max_weight: int
    price: float

class RateTable:
    """What one shipment costs to ship: the price of the first break whose max_weight is at least the billed
    weight. `zone` None prices the parcels without one.
    """

    def __init__(self, breaks: list[RateBreak], zone: str | None = None) -> None: ...
    breaks: list[RateBreak]
    """At least one, max_weight strictly ascending."""
    zone: str | None

class BoxSizingProblem:
    """The problem and its solution. Element access of `boxes` and `parcels` returns copies: write the parcels'
    boxes with set_assignment, or replace a whole list.
    """

    def __init__(
        self,
        boxes: list[Box],
        parcels: list[Parcel],
        max_box_types: int | None = None,
        warm_start: bool = False,
        rate_tables: list[RateTable] = ...,
    ) -> None: ...
    boxes: list[Box]
    parcels: list[Parcel]
    rate_tables: list[RateTable]
    """One per zone; empty = no shipping prices (shipping_cost is 0). Element access returns copies: replace the
    list.
    """
    max_box_types: int | None
    """How many distinct boxes may be in use, the required ones included; None = no limit."""
    warm_start: bool
    """Start the next solve from the parcels' boxes. Every solve resets it to False."""
    @property
    def score(self) -> Score: ...
    def box_count(self) -> int: ...
    def parcel_count(self) -> int: ...
    def box_types_used(self) -> int:
        """Distinct boxes in use: those a parcel ships in and the required ones."""
    def void_volume(self) -> int:
        """Sum over the assigned parcels of quantity * (box volume - parcel volume); a parcel larger than its box
        counts 0.
        """
    def fill_ratio(self) -> float:
        """Shipped parcel volume / shipped box volume; 0.0 when nothing is assigned. A parcel larger than its box
        counts as the box's volume, so the ratio is at most 1.
        """
    def parcels_per_box(self) -> list[int]:
        """Shipments per box: the quantities of its parcels, summed."""
    def board_area(self) -> int:
        """Sum over the assigned parcels of quantity * 2 (lw + lh + wh) of their box."""
    def billed_weight_per_box(self) -> list[int]:
        """Per box, the sum of quantity * billed weight over its parcels. A shipment bills its weight, or the box's
        dimensional weight (ceil(volume / dim_divisor)) when that is more.
        """
    def shipping_cost_per_box(self) -> list[float]:
        """Per box, the sum of quantity * the price of the billed weight over its parcels; a parcel whose zone has
        no table counts 0.
        """
    def assignment(self) -> list[int]:
        """The current box per parcel (-1 = unassigned)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write every parcel's box (range-checked when scored or solved)."""

def calculate_score(problem: BoxSizingProblem, constraints: Iterable[Any] | None = ...) -> Score:
    """The score at the default constraints, or at the picks given; also stored in problem.score.

    Raises ValueError for no candidate box, a repeated or empty id, a side outside 1..2,000,000, a weight or
    max_weight outside 0..1e12, a quantity below 1, a cost that is negative or not finite, max_box_types below
    1, or a box outside -1..box count - 1.

    For the shipping prices also: a dim_divisor below 1; a rate table that repeats a zone, has no breaks, breaks
    out of order or a negative price; a parcel without a rate table (when it has a zone or there are tables); a
    billed weight above its table's top break in a box that takes the parcel.

    And for totals a double cannot hold exactly: summed quantities x the largest box volume above 2^53, or x the
    heaviest billed weight once weight is billed.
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
        """False by default here: a kick re-places the ruined parcels one at a time, and each goes back to its old
        size.
        """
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

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: the moves on the set of sizes, each with an equal part of their share of steps,
        and your own in C++ (`libraries`).
        """

        share: float
        """Share of the steps left by the built-in strategies that CloseBoxMove, OpenBoxMove, SwapBoxMove and the
        small moves (change, swap) divide equally (1 = all of them).
        """
        close_box: bool
        """CloseBoxMove: take one size out of use and send its parcels to the cheapest remaining size that takes
        them.
        """
        open_box: bool
        """OpenBoxMove: put one more size into use and pull in every parcel it serves cheaper. No move at
        max_box_types.
        """
        swap_box: bool
        """SwapBoxMove: open a size and close another in one step, three times in four the one whose closing costs
        the least. At max_box_types it is the only way to another set of sizes.
        """
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
        docs/move-libraries.md.
        """
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

    custom_moves: CustomMoves
    """A step's move: the moves on the set of sizes, and your own in C++ (`libraries`)."""

    class Moves:
        """``config.moves``: A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

        change_weight: float
        swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(8 * box count, 100, 800)."""
        reheat: bool
        """When two histories pass without an improving step, late acceptance refills its history with a score just
        below its best (0.5% to 8% of the soft score, in turn), so the search can leave a set of sizes no single
        move improves. False: plain late acceptance, which only descends from the greedy construction.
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
    """A greedy construction over the sizes, then late acceptance with CloseBoxMove, OpenBoxMove and SwapBoxMove.

    Solves in place: sets parcel.box and problem.score and resets warm_start. The boxes on the parcels are
    ignored unless warm_start is set. Raises ValueError for what calculate_score refuses, for a parcel that fits
    none of the candidate boxes (by size and weight) and for more required boxes than max_box_types.
    """

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, problem: BoxSizingProblem) -> None: ...
    def solve_with_constraints(self, problem: BoxSizingProblem, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see `optimaru.box_sizing.constraints`); None = the
        default set. A name may be picked several times, each pick with its own knobs, and the picks add up.

        The construction and the moves price the sizes with the picked weights of void_volume_cost, box_cost,
        board_area_cost, shipping_cost and box_type_cost. They ignore level, exponent and offset, which only
        change how a step is scored.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(problem: BoxSizingProblem, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}.

    "costs" has one entry per candidate box, an empty one included, or one total for box_type_limit_cost and
    box_type_cost.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.box_sizing.constraints.score()` turns it into
    a score. Raises ValueError as calculate_score does.
    """

def recommend_placements(
    problem: BoxSizingProblem, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a parcel id, best first: "value" (a box id), "score", "score_change" and
    "constraints". Read-only.
    """

def explain_placements(problem: BoxSizingProblem, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
