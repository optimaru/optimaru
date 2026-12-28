"""Type stubs of the pickup-and-delivery C++ solver.

Times are integer seconds from a common day start. The decision is each vehicle's `node_indices`, its route in
order; a stop in no route is unassigned. Scores are hard / medium / soft, compared in that order. Medium is the
service minutes of the unassigned requests, which the engine folds into soft as medium * 10^9.
"""

import enum
from collections.abc import Iterable, Sequence
from typing import Any, Callable, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class AcceptorType(enum.Enum):
    """Local-search acceptance criterion."""

    HILL_CLIMBING = ...
    LATE_ACCEPTANCE = ...
    ENTITY_TABU = ...
    SIMULATED_ANNEALING = ...
    GREAT_DELUGE = ...
    STEP_COUNTING_HILL_CLIMBING = ...
    RECORD_TO_RECORD_TRAVEL = ...

class OperatorSelectionType(enum.Enum):
    """How the search chooses the next ruin operator."""

    ROULETTE_WHEEL = ...
    SEGMENTED_ROULETTE_WHEEL = ...
    ALPHA_UCB = ...
    RANDOM = ...

class Score:
    @property
    def hard(self) -> int: ...
    @property
    def medium(self) -> int: ...
    @property
    def soft(self) -> int: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Location:
    def __init__(self, latitude: float, longitude: float) -> None: ...
    latitude: float
    longitude: float
    index: int
    """Row and column in the travel matrices; set by PdpRoutePlan."""

class Node:
    """One stop: the pickup or the dropoff of a request."""
    def __init__(
        self,
        id: str,
        location_index: int,
        min_start_time: int,
        max_end_time: int,
        service_duration: int,
        delivery_index: int,
        pickup: bool,
    ) -> None: ...
    id: str
    location_index: int
    min_start_time: int
    max_end_time: int
    service_duration: int
    delivery_index: int
    """The request this stop belongs to, an index into PdpRoutePlan.deliveries."""
    pickup: bool
    """True for the pickup, False for the dropoff."""
    vehicle_index: int
    """Derived: the serving vehicle (-1 = unassigned)."""
    arrival_time: int
    """Derived: arrival in seconds (-1 = unassigned)."""

class Delivery:
    """One request: a pickup, a dropoff, and the load between them."""
    def __init__(
        self,
        id: str,
        pickup_node_index: int,
        dropoff_node_index: int,
        demand: int,
        order_time: int = 0,
        required_vehicle_index: int = -1,
        group_index: int = -1,
    ) -> None: ...
    id: str
    pickup_node_index: int
    dropoff_node_index: int
    demand: int
    """Added to the vehicle's load at the pickup, removed at the dropoff."""
    order_time: int
    """When the request was placed, in plan seconds; negative when before the plan's start."""
    required_vehicle_index: int
    """The vehicle this request must ride on, an index into PdpRoutePlan.vehicles; -1 = any."""
    group_index: int
    """The requests of a group ride one vehicle together, or all stay unassigned (request_group_cost). -1 = no
    group.
    """

class ProfileRequests:
    """The requests one kind of vehicle may not carry (profile_forbidden_request_cost) and those it is preferred
    for (profile_preferred_request_cost). A vehicle names its entry with `Vehicle.profile_requests_index`. Both
    lists hold indices into `PdpRoutePlan.deliveries` in strictly increasing order, none in both.
    """
    def __init__(
        self, forbidden_request_indices: list[int] = ..., preferred_request_indices: list[int] = ...
    ) -> None: ...
    forbidden_request_indices: list[int]
    preferred_request_indices: list[int]

class Vehicle:
    def __init__(
        self,
        id: str,
        capacity: int,
        start_location_index: int,
        departure_time: int = 0,
        max_travel_time: int = 0,
        max_route_duration: int = 0,
        max_end_time: int = 0,
        max_stops: int = 0,
        min_load_ratio: float = 0.0,
        fixed_cost: float = 0.0,
        max_route_radius_meters: float = 0.0,
        end_location_index: int = -1,
        profile_index: int = 0,
        profile_requests_index: int = -1,
    ) -> None: ...
    id: str
    capacity: int
    """The most it carries at any one moment, not a route total."""
    start_location_index: int
    """Where the route starts. Vehicles of one depot should share its index: the search skips equivalent idle
    vehicles by comparing it.
    """
    end_location_index: int
    """Where the route ends; -1 (the default) = open: no leg after the last stop is driven or timed."""
    profile_index: int
    """Which of the plan's matrices the vehicle drives on."""
    profile_requests_index: int
    """The entry of `PdpRoutePlan.profile_requests` that says what the vehicle may carry; -1 (the default) = none."""
    departure_time: int
    max_travel_time: int
    max_route_duration: int
    max_end_time: int
    max_stops: int
    min_load_ratio: float
    fixed_cost: float
    max_route_radius_meters: float
    node_indices: list[int]
    pinned_node_indices: list[int]
    """`node_indices` is the decision: the ordered route (indices into nodes)."""

class PdpRoutePlan:
    """The problem and its routes.

    Constructing it assigns the location indices and takes one driving-seconds and one driving-meters matrix per
    profile, as many profiles as the longer list holds (at least one). A matrix that is None or missing is
    computed from the coordinates (haversine). `profile_requests` lists what each kind of vehicle may not carry
    or is preferred for; an index out of range, a list out of order, a request in both lists or a required
    vehicle whose profile forbids the request raises ValueError.
    """
    def __init__(
        self,
        name: str,
        locations: list[Location],
        vehicles: list[Vehicle],
        nodes: list[Node],
        deliveries: list[Delivery],
        durations: list[list[list[int]] | None] | None = None,
        distances: list[list[list[int]] | None] | None = None,
        profile_requests: list[ProfileRequests] = ...,
    ) -> None: ...
    name: str
    locations: list[Location]
    vehicles: list[Vehicle]
    nodes: list[Node]
    deliveries: list[Delivery]
    @property
    def profile_requests(self) -> list[ProfileRequests]: ...
    unassigned_node_indices: list[int]
    """The stops in no route. A request is unassigned when both its stops are here; with exactly one here it is
    broken, which costs hard.
    """
    @property
    def score(self) -> Score: ...
    @property
    def profile_count(self) -> int: ...
    def driving_time(self, from_location: int, to_location: int, profile: int = 0) -> int:
        """Driving seconds between two location indices in a profile."""
    def driving_distance(self, from_location: int, to_location: int, profile: int = 0) -> int:
        """Driving meters between two location indices in a profile."""
    def routes(self) -> dict[str, list[str]]:
        """Vehicle id -> ordered stop ids."""
    def unassigned_delivery_ids(self) -> list[str]:
        """The ids of the requests with no stop on a route."""
    def rebuild_unassigned_pool(self) -> None:
        """Recompute unassigned_node_indices from the current routes."""

def calculate_score(plan: PdpRoutePlan) -> Score:
    """Recompute the derived fields and the score at the default constraints, also stored in plan.score."""

def build_random_instance(request_count: int, vehicle_count: int, seed: int = 0) -> PdpRoutePlan:
    """A random instance, for demos and benchmarks."""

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

    class Construction:
        """``config.construction``: The first solution s0."""

        first_fit_decreasing: bool
        """Construction order: tightest time window and largest demand first (True), or input order (False)."""
        pair_heuristic: bool
        """Construct with the cheapest feasible insertion of whole requests."""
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
        step_limit: int
        unimproved_step_limit: int
        unimproved_time_limit_seconds: float
        target_score: tuple[int, int, int]
        """(hard, medium, soft): stop once the best score reaches this. -(2**63) on medium or soft compares hard
        only, so (0, -(2**63), -(2**63)) stops at the first feasible solution.
        """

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
    """When a stalled search is kicked, and the kick: a large ruin and recreate taken whatever it scores."""

    class Strategies:
        """``config.strategies``: A step's move: built-in strategies, each with its weight as its share of steps."""

        ruin_recreate_weight: float
        ruin_recreate_max_ruin: int
        descent_weight: float
        descent_max_sweeps: int
        route_elimination_weight: float
        route_elimination_max_size: int

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        pair: bool
        pair_exchange: bool
        pair_exchange_min_nodes: int
        """Only with at least this many stops (300); 0 = always."""
        pair_repair_probability: float
        pair_assignment_probability: float
        """The share of pair moves that unassign a request or route an unassigned one."""
        bundle: bool
        """Move requests whose pickups follow each other on a route to another route together, or swap two such
        bundles.
        """
        bundle_max_requests: int
        """The most requests in one bundle, a group counting as one."""
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
        docs/move-libraries.md.
        """
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

    custom_moves: CustomMoves
    """A step's move: this use case's own moves, which divide their share of the steps equally (one part stays with
    the small moves), and your own in C++ (`libraries`).
    """

    class Moves:
        """``config.moves``: A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

        relocate_weight: float
        list_swap_weight: float
        two_opt_weight: float
        or_opt_weight: float
        tail_swap_weight: float
        inter_exchange_weight: float
        inter_exchange_max_segment: int

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        driving_time_nearby: bool
        driving_time_nearby_size: int
        driving_time_nearby_probability: float

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        rule: AcceptorType
        late_acceptance_size: int
        """LATE_ACCEPTANCE: 0 = auto, clamp(4 * len(nodes), 200, 1600) up to 60 stops, 5 above."""
        entity_tabu_size: int
        """ENTITY_TABU: for how many steps a moved entity stays tabu (7; >= 0)."""
        simulated_annealing_starting_temperature: tuple[int, float]
        """SIMULATED_ANNEALING: the (hard, soft) starting temperature, cooling to 0 over the solve. (0, 0), the
        default, = auto: hard 0, soft = simulated_annealing_temperature_fraction x |start soft| (at least 1),
        without the medium level.
        """
        simulated_annealing_temperature_fraction: float
        """The auto temperature's fraction of the start's soft level, without the medium level (0.01; > 0)."""
        great_deluge_water_level_step: tuple[int, float]
        """GREAT_DELUGE: how much the (hard, soft) water level rises per step from the start's score. (0, 0), the
        default, leaves it there: only moves that keep the score at or above the start's are taken. Here, and in
        an explicit starting temperature, one medium unit (a service minute of an unassigned request) counts
        10^9 on soft.
        """
        step_counting_hill_climbing_size: int
        """STEP_COUNTING_HILL_CLIMBING: the bar is reset to the current score every this many steps (400; > 0)."""
        record_to_record_start_gap: float
        """RECORD_TO_RECORD_TRAVEL: the gap below the best score still accepted at the start of the solve, as a
        fraction of the start's |soft| (0.02; >= 0). Medium counts here at 10^9 per unit, so a start that leaves
        requests unassigned widens the gap.
        """
        record_to_record_end_gap: float
        """RECORD_TO_RECORD_TRAVEL: the gap at the end of the solve (0.0 by default; >= 0)."""

    acceptance: Acceptance
    """Whether the candidate becomes the current solution."""

    class RuinRecreate:
        """``config.ruin_recreate``: The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

        pair_ruin: bool
        """Ruin whole requests in the kick."""
        request_ruin: bool
        """Take a few requests out of their routes and put each back, pickup and dropoff together, at its cheapest
        feasible pair of slots (in random order or by `ruin_recreate.regret_k`, with
        `ruin_recreate.blink_rate`). Unassigned requests join in.
        """
        request_ruin_max_requests: int
        """The most requests taken out at once, and never more than two fifths of the plan's. A request brings its
        whole group, which can take the count past that.
        """
        selection_type: OperatorSelectionType
        operator_decay: float
        rewards: list[float]
        """Four rewards, indexed NEW_BEST / BETTER / ACCEPTED / REJECTED."""
        selection_segment_length: int
        selection_alpha: float
        sisr_ruin: bool
        route_ruin: bool
        sisr_max_string_removals: int
        sisr_max_string_size: int
        regret_k: int
        """Repair: >= 2 = regret-k insertion, 0 or 1 = greedy."""
        blink_rate: float

    ruin_recreate: RuinRecreate
    """The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

    class Run:
        """``config.run``: Seeds, parallel starts and debugging aids."""

        random_seed: int
        parallel_solver_count: int
        """Independent parallel starts; the best final score wins."""
        full_assert: bool
        """Check every incremental score against a full recompute (debugging, much slower)."""
        on_new_best: Callable[[int, Score], None] | None
        """Called with (step, best score) on every new best solution. The score has the levels of plan.score."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Construction, then local search with moves and ruins of whole requests. Solves in place: fills
    vehicle.node_indices, the unassigned stops, the derived fields and plan.score.
    """
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, plan: PdpRoutePlan) -> None:
        """Solve on the default constraints."""
    def solve_with_constraints(self, plan: PdpRoutePlan, constraints: Iterable[Any] | None = ...) -> None:
        """Solve on a chosen constraint list (see optimaru.pickup_delivery.constraints); None = the defaults.

        A name may be picked several times: each pick has its own knobs, and the picks add up.
        profile_forbidden_request_cost is always scored hard on a plan with forbidden requests, at its defaults
        unless the list has a hard instance. A plan with preferred requests needs profile_preferred_request_cost
        in the list (ValueError otherwise).
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order: per vehicle first, then the five globals (paired_request_cost,
    same_vehicle_cost, pickup_before_dropoff_cost, request_group_cost, unassigned_requests_cost).
    """

def constraint_costs(plan: PdpRoutePlan, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "units": [...], "medium_fold": {"kind": "into_soft", "unit":
    1e9}}}.

    "costs" has one entry per vehicle plus a last one for the unassigned requests, or one total for a global
    constraint. "units" lists the vehicles the constraint evaluates; the globals have none, nor do
    required_vehicle_cost and squared_order_age_cost, which evaluate every entry, the last one included.
    "medium_fold" is on every entry.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>"; a plan with forbidden requests also gets
    profile_forbidden_request_cost, as in a solve. `optimaru.pickup_delivery.constraints.score()` turns it into
    a score.
    """

def recommend_placements(
    plan: PdpRoutePlan, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a request id, best first: "list" (a vehicle id), "positions" (of the pickup, then
    of the dropoff), "score", "score_change" and "constraints". Read-only. A request in a group of several is
    refused (ValueError).
    """

def explain_placements(plan: PdpRoutePlan, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """What each routed request costs, by constraint (the score with it unassigned), and for each unassigned one
    its best place and "blocked_by". Read-only. Requests in a group of several are skipped: their group moves
    together.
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
    """The constraint catalog, in list_constraints() order. default_enabled is False for the constraints at weight
    0. The last row, disruption_cost, is in no default set: it needs a reference plan.
    """
