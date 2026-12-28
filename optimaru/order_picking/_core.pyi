"""Type stubs of the order-picking C++ solver.

Each trolley's ordered `pick_task_indices` is the decision; a pick task in no list is unassigned.
`trolley_index`, `previous_pick_task` and `next_pick_task` of a pick task are derived from the lists.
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

class Side:
    """Side of a shelving: LEFT or RIGHT."""

    LEFT: Side
    RIGHT: Side

class WarehouseLocation:
    """A spot in the warehouse.

    On a grid: the shelving (column 0 = A, shelving_row 0 = row 1), its side and the row 0..shelving_height on
    that side. The constructor makes one of these; `OrderPickingSolution` and `Solver.solve` check that it is
    inside the grid.

    A named location comes from `Warehouse.location(id)`. A solution of another warehouse refuses it
    (ValueError).
    """

    def __init__(self, column: int, shelving_row: int, side: Side, row: int) -> None: ...
    @property
    def column(self) -> int: ...
    @property
    def shelving_row(self) -> int: ...
    @property
    def side(self) -> Side: ...
    @property
    def row(self) -> int: ...
    @property
    def index(self) -> int:
        """The index of a named location in `Warehouse.location_ids`; -1 for a grid location."""
    @property
    def shelving_id(self) -> str:
        """The shelving id of a grid location, e.g. "(A,1)" (columns beyond Z: "(AA,1)")."""

class Warehouse:
    """The layout of a warehouse: a grid of shelvings, or named locations.

    `Warehouse()` is the default grid: 5 columns (A..E) x 3 shelving rows (1..3) of shelvings 2 m wide and 10 m
    tall, 3 m apart. The arguments give another size, in whole meters: `column_count` 1..18278,
    `shelving_row_count` 1..10000, and `shelving_width`, `shelving_height`, `shelving_padding` 1..1000 each
    (ValueError outside). A shelving side has the rows 0..`shelving_height`.

    `Warehouse.from_distances(location_ids, distances)` is a warehouse of named locations.
    """

    MAX_COLUMN_COUNT: int
    """18278: columns A..ZZZ."""
    MAX_SHELVING_ROW_COUNT: int
    """10000."""
    MAX_SHELVING_SIZE: int
    """1000: the most meters of shelving width, height and padding."""
    MAX_DISTANCE: int
    """1000000: the longest distance of a table of named locations, in meters."""
    MAX_LOCATIONS: int
    """4096: the most named locations of a warehouse."""

    def __init__(
        self,
        column_count: int = 5,
        shelving_row_count: int = 3,
        shelving_width: int = 2,
        shelving_height: int = 10,
        shelving_padding: int = 3,
    ) -> None: ...
    @staticmethod
    def from_distances(location_ids: list[str], distances: list[list[int]]) -> Warehouse:
        """A warehouse of named locations: `distances[i][j]` is the whole meters from `location_ids[i]` to
        `location_ids[j]`.

        The table is square, over at most 4096 ids, and may be asymmetric. Raises ValueError for a repeated id,
        a distance outside 0..1000000 or a location that is not 0 from itself.
        """
    @property
    def is_grid(self) -> bool:
        """True for a grid, False for named locations."""
    @property
    def column_count(self) -> int: ...
    @property
    def shelving_row_count(self) -> int: ...
    @property
    def shelving_width(self) -> int: ...
    @property
    def shelving_height(self) -> int: ...
    @property
    def shelving_padding(self) -> int: ...
    @property
    def location_ids(self) -> list[str]:
        """The ids of the named locations; empty for a grid."""
    def location(self, id: str) -> WarehouseLocation:
        """The named location with this id. Raises ValueError for an unknown id and on a grid."""
    def location_id(self, location: WarehouseLocation) -> str:
        """The id of a named location, or the shelving id of a grid one."""

class Order:
    def __init__(self, id: str) -> None: ...
    id: str

class PickTask:
    """One order item to pick, an element of a trolley's pick list."""

    def __init__(
        self,
        id: str,
        order_index: int,
        volume: int,
        location: WarehouseLocation,
        product_name: str = "",
    ) -> None: ...
    id: str
    order_index: int
    product_name: str
    volume: int
    location: WarehouseLocation
    trolley_index: int
    """Derived: index of its trolley (-1 = unassigned)."""
    previous_pick_task: int
    """Derived: the previous pick in the trolley's list (-1 = none)."""
    next_pick_task: int
    """Derived: the next pick in the trolley's list (-1 = none)."""
    def is_last(self) -> bool:
        """True when no pick follows it."""

class Trolley:
    def __init__(
        self,
        id: str,
        bucket_count: int,
        bucket_capacity: int,
        location: WarehouseLocation,
    ) -> None: ...
    id: str
    bucket_count: int
    bucket_capacity: int
    location: WarehouseLocation
    pick_task_indices: list[int]
    """The decision: indices into pick_tasks, in picking order."""

class OrderPickingSolution:
    """The problem and its solution: the trolleys' pick lists and the score."""

    def __init__(
        self,
        orders: list[Order],
        trolleys: list[Trolley],
        pick_tasks: list[PickTask],
        warehouse: Warehouse | None = None,
    ) -> None:
        """`warehouse` is the layout of the locations; None is the default grid.

        Raises ValueError for a trolley or a pick task at a location outside it (also a grid location in a
        warehouse of named locations, and the reverse), and for two orders, two trolleys or two pick tasks with
        one id. Every solve and score checks this again.
        """
    @property
    def warehouse(self) -> Warehouse: ...
    @property
    def orders(self) -> list[Order]: ...
    trolleys: list[Trolley]
    @property
    def pick_tasks(self) -> list[PickTask]: ...
    @property
    def score(self) -> Score: ...
    def routes(self) -> dict[str, list[str]]:
        """{trolley id: [pick task ids]} in pick order."""

def calculate_distance(start: WarehouseLocation, end: WarehouseLocation, warehouse: Warehouse | None = None) -> int:
    """Meters between two locations of `warehouse` (None = the default grid). Raises ValueError for a location that
    is not in it.
    """

def distance_to_travel(solution: OrderPickingSolution, trolley_index: int) -> int:
    """One trolley's round trip in meters. Raises ValueError for a location outside the solution's warehouse."""

def update_shadow_variables(solution: OrderPickingSolution) -> None:
    """Derive the pick tasks' derived fields from the pick lists again."""

def calculate_score(solution: OrderPickingSolution) -> Score:
    """The score at the default constraints, also stored in solution.score. Refreshes the derived fields."""

def generate_demo_data(
    trolleys_count: int = 5,
    bucket_count: int = 4,
    bucket_capacity: int = 48000,
    orders_count: int = 8,
    random_seed: int = 37,
) -> OrderPickingSolution:
    """The demo warehouse, the same for the same random_seed."""

build_demo_data = generate_demo_data  # the name before 0.5.1

class SolverConfig:
    """The solver settings, by stage of the solve. Read and write one as ``config.<group>.<name>``, or give whole
    groups when making it: ``SolverConfig(stop={"time_limit_seconds": 10})``. See `optimaru._config`.
    """

    def __init__(
        self,
        *,
        stop: dict[str, object] | None = None,
        perturbation: dict[str, object] | None = None,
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
        unimproved_time_limit_seconds: float
        step_limit: int
        unimproved_step_limit: int
        target_score: tuple[int, float]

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

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        order_consolidate: bool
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

        relocate_weight: float
        list_swap_weight: float
        two_opt_weight: float
        or_opt_weight: float
        tail_swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        distance_nearby: bool
        distance_nearby_probability: float
        distance_nearby_size: int

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(4 * pick task count, 200, 1600). The automatic length ends on a descent over the
        last tenth of the limit; one you set does not.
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
        full_assert: bool
        on_new_best: Callable[[int, Score], None] | None

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, solution: OrderPickingSolution) -> None:
        """Solves in place: sets the pick lists, the derived fields and solution.score.

        Do not read, copy, score or solve the same solution from another thread meanwhile: the solve keeps its
        distance table on it.
        """

    def solve_with_constraints(self, solution: OrderPickingSolution, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see `optimaru.order_picking.constraints`); None = the
        default set. A name may be picked several times, each pick with its own knobs, and the picks add up.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(
    solution: OrderPickingSolution, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}.

    "costs" has one entry per trolley, an empty one included. The meters walked are the sum of the two distance
    entries, the (order, trolley) pairs the sum of order_split_by_trolley_cost.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.order_picking.constraints.score()` turns it
    into a score.
    """

def recommend_placements(
    solution: OrderPickingSolution, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a pick task id, best first: "list" (a trolley id) and "positions", "score",
    "score_change" and "constraints". Read-only.
    """

def explain_placements(solution: OrderPickingSolution, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """For each placed one, the score with it taken out (to the unassigned pool where there is one), by constraint.
    For each unplaced one, its best place and "blocked_by". Read-only.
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
