"""Type stubs of the container-loading C++ solver.

The problem object holds the solution: every container's `items`, item indices in loading order.
`calculate_score` and every solve derive from it where each item stands and write that on the item (`container`,
`sequence`, `x`, `y`, `z`, `placed_length`, `placed_width`, `placed_height`).

x runs along a container's `length` (0 = the closed end, the door is at x = length), y along its `width`, z up.
Lengths and weights are whole numbers in the caller's unit.

An item can stand where it blocks or overloads others, or be left out. The decoder chooses by the weights of the
last solve's constraints (the defaults on a problem never solved).
"""

from collections.abc import Callable, Iterable, Sequence
from enum import Enum
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Rotation(Enum):
    """The orientations an item may have."""

    ALL = 0
    """The six axis-parallel orientations."""
    UPRIGHT = 1
    """The height stays vertical: as given, or turned by 90 degrees."""
    FIXED = 2
    """As given."""

class Item:
    """One box. The fields after `manual_unload` are derived: `calculate_score` and every solve write them."""

    def __init__(
        self,
        id: str,
        length: int,
        width: int,
        height: int,
        weight: int = 0,
        rotations: Rotation = ...,
        max_load_on_top: int | None = None,
        unload_order: int | None = None,
        group: str | None = None,
        bottom_only: bool = False,
        max_stack_layers: int | None = None,
        stack_group: str | None = None,
        priority: int = 1,
        optional: bool = False,
        allowed_containers: list[str] = ...,
        segregation_class: str | None = None,
        manual_unload: bool = False,
    ) -> None: ...
    id: str
    length: int
    """Size along x before any rotation (1 to 1,000,000)."""
    width: int
    height: int
    weight: int
    """0 to 1,000,000,000."""
    rotations: Rotation
    max_load_on_top: int | None
    """Weight this item can carry; 0 = nothing on top, None = no limit."""
    unload_order: int | None
    """Lower leaves first (a route's stop number). None = no order."""
    group: str | None
    """Items of one group belong in one container."""
    bottom_only: bool
    """Only on the floor (z = 0); other items may stand on it."""
    max_stack_layers: int | None
    """At most this many items in a column through it, itself included (>= 1); None = no limit."""
    stack_group: str | None
    """The group the problem's stacking_rules name."""
    priority: int
    """What leaving it out costs (1 to 1,000,000)."""
    optional: bool
    """Loaded where there is room. Left out, it counts in optional_item_cost (soft) instead of unplaced_item_cost,
    and not against max_weight. The decoder leaves it out where it would put the placed weight above max_weight.
    """
    allowed_containers: list[str]
    """The containers it may go in, by id or tag; [] = any. In another container it finds no place."""
    segregation_class: str | None
    """The class the problem's segregation_rules name."""
    manual_unload: bool
    """Lifted off by hand: on top of an item that leaves earlier, it is not in that item's way."""
    @property
    def container(self) -> int:
        """Index of the container it stands in; -1 = not placed."""
    @property
    def sequence(self) -> int:
        """Position among its container's placed items, from 0; -1 = not placed."""
    @property
    def x(self) -> int: ...
    @property
    def y(self) -> int: ...
    @property
    def z(self) -> int: ...
    @property
    def placed_length(self) -> int:
        """Size along x after rotation; 0 = not placed."""
    @property
    def placed_width(self) -> int: ...
    @property
    def placed_height(self) -> int: ...
    def is_placed(self) -> bool: ...

class Container:
    """One physical space: a pallet, a rack bay, a cargo space, a carton. The fields after `items` are derived:
    `calculate_score` and every solve write them.
    """

    def __init__(
        self,
        id: str,
        length: int,
        width: int,
        height: int,
        max_weight: int | None = None,
        cost: float = 1.0,
        items: list[int] = ...,
        max_stack_height: int | None = None,
        max_offset_length: float | None = None,
        max_offset_width: float | None = None,
        tags: list[str] = ...,
        tare_weight: int | None = None,
        axle_groups: list[tuple[str, int, int, int | None]] = ...,
        dim_divisor: int | None = None,
        zone: str | None = None,
    ) -> None: ...
    id: str
    length: int
    """Inner size along x, from the closed end to the door (1 to 1,000,000)."""
    width: int
    height: int
    max_weight: int | None
    cost: float
    """What using this container costs (1 = count containers)."""
    max_stack_height: int | None
    """How high the load may reach, if less than `height` (1 to 1,000,000). None = up to `height`."""
    max_offset_length: float | None
    """How far the load's centre of gravity may be from the centre along x, as a share of half the length (0 to 1).
    None = no limit.
    """
    max_offset_width: float | None
    """The same along y, as a share of half the width. None = no limit."""
    tags: list[str]
    """Names an item's allowed_containers may use besides the id."""
    tare_weight: int | None
    """The vehicle's empty weight, taken at the middle of the cargo space. Refused together with an empty_load on
    the axle groups.
    """
    axle_groups: list[tuple[str, int, int, int | None]]
    """(id, position, max_load, empty_load): two axle groups, front then rear, or none. position is along x from
    the closed end; negative = ahead of it.
    """
    dim_divisor: int | None
    """Dimensional-weight divisor (1 to 2**62): in use, the container bills at least ceil(volume / dim_divisor).
    None = it bills its weight alone.
    """
    zone: str | None
    """Which rate table prices it (RateTable.zone); None = the table without a zone."""
    items: list[int]
    """The decision: item indices in loading order."""
    @property
    def placed_items(self) -> list[int]:
        """The items of the list that found a place, in loading order."""
    @property
    def unplaced_items(self) -> list[int]:
        """The items of the list that found none."""
    @property
    def loaded_weight(self) -> int:
        """Weight of the placed items."""
    @property
    def loaded_volume(self) -> int:
        """Volume of the placed items."""
    @property
    def used_length(self) -> int:
        """Largest x + placed_length of a placed item; 0 when empty."""
    @property
    def fill_ratio(self) -> float:
        """loaded_volume / the container's volume."""
    @property
    def axle_loads(self) -> list[tuple[int | None, list[float]]]:
        """With axle groups: (after_stop, loads) at departure (None) and after each stop, one load per axle group.
        [] without them.
        """
    @property
    def unloading_violations(self) -> list[tuple[int, int, str]]:
        """The pairs unloading_order_cost counts: (item, blocks, kind), item indices. `item` leaves later and is in
        the way of `blocks`, between it and the door ("door") or on top of it ("top").
        """
    @property
    def billed_weight(self) -> int:
        """max(loaded_weight + tare_weight, ceil(volume / dim_divisor)); 0 without a placed item."""
    @property
    def shipping_cost(self) -> float:
        """The price of billed_weight in the rate table of its zone; 0 without rate tables or a placed item."""

class RateBreak:
    """One weight break of a rate table: a shipment billed at most max_weight costs price."""

    def __init__(self, max_weight: int, price: float) -> None: ...
    max_weight: int
    price: float

class RateTable:
    """What one used container costs to ship: the price of the first break whose max_weight is at least the billed
    weight. One table per zone; the one without a zone prices the containers without one.
    """

    def __init__(self, breaks: list[RateBreak], zone: str | None = None) -> None: ...
    zone: str | None
    breaks: list[RateBreak]
    """At least one, max_weight strictly ascending (0 to 2**62), prices finite and >= 0."""

class ContainerLoadingProblem:
    """The problem and its solution. Element access of `containers` and `items` returns copies: write loading
    orders with set_loading, or assign a whole list back.

    Raises ValueError for:

    - ids and lists: a repeated id, an item listed twice, items without a container, `allowed_containers` naming
      no container's id or tag
    - sizes and weights: a size outside 1..1,000,000, a weight outside 0..1,000,000,000, a negative limit or
      cost
    - limits: `min_support_ratio` outside (0, 1], `max_stack_layers` outside 1..1,000,000,000,
      `max_stack_height` outside 1..1,000,000, an offset limit outside 0..1, `priority` outside 1..1,000,000,
      `reach_length` outside 0..1,000,000
    - rules: a stacking rule with an empty group, a group rule for no item's group, a group with two rules, a
      segregation rule without a class or with a distance outside 1..1,000,000, a stop zone of a length outside
      1..1,000,000, two zones for one stop
    - axles: not exactly two groups or both at one place, a negative axle limit, empty load or tare, one empty
      load without the other or with a tare
    - shipping: `dim_divisor` outside 1..2**62, a container zone without its rate table, a rate table without
      breaks, repeated for one zone, with breaks not strictly ascending or a negative price, a container whose
      billed weight can pass its table's top break
    """

    def __init__(
        self,
        containers: list[Container],
        items: list[Item],
        min_support_ratio: float = 0.8,
        stacking_rules: list[tuple[str, str]] = ...,
        group_rules: list[tuple[str, bool, bool]] = ...,
        segregation_rules: list[tuple[str, str, int | None]] = ...,
        reach_length: int = 0,
        stop_zones: list[tuple[int, int]] = ...,
        rate_tables: list[RateTable] = ...,
    ) -> None: ...
    containers: list[Container]
    items: list[Item]
    min_support_ratio: float
    """Share of an item's base that must rest on the floor or on other items, in (0, 1]."""
    stacking_rules: list[tuple[str, str]]
    """(top, bottom): items whose stack_group is top may not stand on items whose stack_group is bottom. Everything
    else is allowed.
    """
    group_rules: list[tuple[str, bool, bool]]
    """(group, all_or_none, single_container): load the group's items all or none, and in one container."""
    segregation_rules: list[tuple[str, str, int | None]]
    """(a, b, distance): items of classes a and b in different containers (distance None), or at least `distance`
    apart in the floor plane.
    """
    reach_length: int
    """0 = strict. Above 0, an item that leaves later is not in the way when it is wholly within this distance of
    the earlier item's door-side face (unloading_order_cost).
    """
    stop_zones: list[tuple[int, int]]
    """(unload_order, length): one zone per stop along every container's length, from the door; the last reaches
    back to the closed end (stop_zone_cost). [] = none.
    """
    rate_tables: list[RateTable]
    """Shipping prices by billed weight, one table per zone (shipping_cost). [] = none."""
    @property
    def score(self) -> Score: ...
    def loading(self) -> list[list[int]]:
        """The decision: per container, the item indices in loading order."""
    def set_loading(self, loading: list[list[int]]) -> None:
        """Write every container's loading order, one list of item indices per container. Raises ValueError for a
        wrong number of lists, an index out of range or an item listed twice.
        """
    def containers_used(self) -> int:
        """Containers with a placed item, as of the last calculate_score or solve."""
    def unplaced_items(self) -> list[int]:
        """Indices of the items without a place or in no list, as of the last calculate_score or solve."""

def calculate_score(problem: ContainerLoadingProblem) -> Score:
    """The score at the default constraints, also stored in problem.score. Decodes every container and writes where
    each item stands.

    The places are those of the last solve, even when it had other constraints (see the module docstring).
    Raises ValueError for what ContainerLoadingProblem refuses. An item in no container's list costs nothing (a
    solve lists every item).
    """

def update_placements(problem: ContainerLoadingProblem) -> None:
    """Decode every container and write where each item stands, without touching problem.score. calculate_score and
    every solve do this too.
    """

def generate_demo_data(
    item_count: int = 40, container_count: int = 4, random_seed: int = 37
) -> ContainerLoadingProblem:
    """The demo: boxes of six kinds (mm and g; one kind fragile) for pallets of 1200 x 800 x 1500 mm that carry 600
    kg each, for three stores in turn (the groups "store-1" to "store-3"). The same for the same random_seed.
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
        """``config.construction``: How the first solution is built."""

        first_fit_decreasing: bool
        """True (default): the items in no list go in group by group, largest first, each into the first container
        that takes it. Before that the later stops go first, and within them the bottom_only items, with those
        that have a max_load_on_top last. False: the engine's cheapest insertion places them.
        """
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
    """How the first solution is built."""

    class Stop:
        """``config.stop``: When the search stops: the first limit reached."""

        time_limit_seconds: float
        """Wall-clock budget (30 s). 0 returns the construction unchanged."""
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
        """12 here: every place tried for a ruined item is a decode."""
        polish_steps: int
        """1000 here."""

    perturbation: Perturbation
    """When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        empty_container: bool
        """EmptyContainerMove: move all items of one of the least filled containers into the others in a single
        step. An item moves only where it and everything already there keep a place, within the weight limit and
        without a new stacking or unloading violation.
        """
        empty_container_candidates: int
        """EmptyContainerMove picks among this many least filled containers in use (3; 1 = always the least
        filled). Raises ValueError below 1.
        """
        repack: bool
        """RepackPairMove: load the items of two containers in use again, group by group, every second time with an
        empty container as a third. A group stays whole wherever a container has room for it. Made only when
        every load comes out without a violation.
        """
        switch_container: bool
        """SwitchContainerMove: move the load of one container into empty containers of another size or cost that
        cost no more, as it is or split over several. Used only when the containers differ.
        """
        stop_order: bool
        """StopOrderMove: put a container's loading order back in stop blocks, the latest stop first, with one
        change inside one block: an item moved, two swapped, or the block sorted by volume, height, base area,
        depth or at random. Used only when at least two items have an unload_order.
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

        relocate_weight: float
        list_swap_weight: float
        two_opt_weight: float
        or_opt_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        nearby_probability: float
        """How often a small move puts an item next to one of its nearby items: those of the same stop and the
        neighbouring stops, closest in volume first (0.8; 0 = off). Used only when at least half the items have
        an unload_order. A ruin-and-recreate kick then tries only the places next to them.
        """
        nearby_size: int
        """Size of the nearby list (20). Used only when nearby_probability is."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(4 * item count, 200, 1600). The automatic length ends on a descent over the last
        tenth of the limit; one you set does not.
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
    """A first-fit-decreasing construction, then late acceptance over the loading orders with EmptyContainerMove,
    RepackPairMove, SwitchContainerMove, StopOrderMove and ruin and recreate.

    Solves in place: sets every container's `items`, the derived fields and problem.score. The lists the problem
    comes with are the start.
    """

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, problem: ContainerLoadingProblem) -> None: ...
    def solve_with_constraints(self, problem: ContainerLoadingProblem, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see `optimaru.container_loading.constraints`); None =
        the default set. A name may be picked several times, each pick with its own knobs, and the picks add up.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(
    problem: ContainerLoadingProblem, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}.

    "costs" has one entry per container, an empty one included, or one total for group_split_cost,
    incomplete_group_cost and single_container_cost. stacking_rule_cost, balance_limit_cost, segregation_cost,
    axle_load_cost, optional_item_cost and shipping_cost add "units", the containers they evaluate.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.container_loading.constraints.score()` turns
    it into a score. Raises ValueError as calculate_score does.
    """

def recommend_placements(
    problem: ContainerLoadingProblem, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for an item id, best first: "list" (a container id) and "positions" (in its loading
    order, from which the decoder derives the place), "score", "score_change" and "constraints". Read-only.
    """

def explain_placements(problem: ContainerLoadingProblem, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
