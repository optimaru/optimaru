"""Type stubs for `optimaru.pickup_delivery._core` — the pickup-and-delivery C++ solver.

Times are integer seconds from a common day start. Each vehicle's ordered
`node_indices` (its route) is the decision;
a stop in no route is unassigned and lands in `unassigned_node_indices`.

Score (hard / medium / soft, lexicographic), at the default weights: hard =
capacity peak + time-window lateness + the coupling constraints (a request is
routed whole, on one vehicle, pickup before dropoff); medium = -(service
minutes of unrouted requests), folded into the engine's soft as
medium * 10^9; soft = -(total driving seconds). The weights are the C++
components' defaults (constraint_info()).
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
    """Adaptive ruin-operator selection scheme."""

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
        """True when hard >= 0: no hard constraint is violated."""

class Location:
    def __init__(self, latitude: float, longitude: float) -> None: ...
    latitude: float
    longitude: float
    index: int
    """Row/column into the driving-time matrix; set by PdpRoutePlan."""

class Node:
    """One stop: the pickup half or the dropoff half of a request."""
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
    """Index into PdpRoutePlan.deliveries — the request this stop belongs to."""
    pickup: bool
    """True for the pickup half, False for the dropoff half."""
    vehicle_index: int
    """Derived: index of the serving vehicle; -1 == unassigned."""
    arrival_time: int
    """Derived: arrival seconds; -1 == unassigned."""

class Delivery:
    """One transport request: a pickup, a dropoff, and the load between them."""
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
    """When the request was placed, in plan seconds; negative if it was
    already waiting when the plan starts."""
    required_vehicle_index: int
    """Index into PdpRoutePlan.vehicles of the vehicle this request must ride
    on; -1 == any."""
    group_index: int
    """The group this request travels in; -1 == none. The requests that share a
    group ride one vehicle together, or all wait (request_group_cost)."""

class ProfileRequests:
    """What one kind of vehicle may carry: the requests it may not
    (profile_forbidden_request_cost) and those it is preferred for
    (profile_preferred_request_cost). A vehicle names its entry with
    `Vehicle.profile_requests_index`. Both lists hold indices into
    `PdpRoutePlan.deliveries` in strictly increasing order, none in both."""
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
    """Maximum load carried at any one moment, not a route total."""
    start_location_index: int
    """Where the route starts. Vehicles of one depot should share its location
    index: the operators that skip equivalent idle vehicles compare indices."""
    end_location_index: int
    """Where the route ends; -1 (the default) leaves the route open at its last
    stop: no closing leg is driven or timed."""
    profile_index: int
    """Which of the plan's matrices the vehicle drives on."""
    profile_requests_index: int
    """Which entry of `PdpRoutePlan.profile_requests` says what the vehicle may
    carry; -1 (the default) for none."""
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
    """The problem and its routes. Constructing it assigns location indices and
    takes one driving-seconds and one driving-meters matrix per profile: as many
    profiles as the longer list holds (one at least); a matrix not given (None,
    or past the end of its list) is the haversine fallback. `profile_requests` lists
    what each kind of vehicle may not carry or is preferred for (ValueError for an
    index out of range, a list out of order, a request in both lists, a required
    vehicle whose profile forbids the request)."""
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
    """The unassigned pool. A request is dropped when BOTH its stops are here;
    exactly one here is a half-assigned request, which is hard-infeasible."""
    @property
    def score(self) -> Score: ...
    @property
    def profile_count(self) -> int: ...
    def driving_time(self, from_location: int, to_location: int, profile: int = 0) -> int:
        """Driving seconds between two location indices in a profile."""
    def driving_distance(self, from_location: int, to_location: int, profile: int = 0) -> int:
        """Driving meters between two location indices in a profile."""
    def routes(self) -> dict[str, list[str]]:
        """Vehicle id -> ordered stop ids (convenience view)."""
    def unassigned_delivery_ids(self) -> list[str]:
        """Ids of the requests left entirely unrouted."""
    def rebuild_unassigned_pool(self) -> None:
        """Recompute unassigned_node_indices from the current routes."""

def calculate_score(plan: PdpRoutePlan) -> Score:
    """Recompute the derived fields and the score (also stores plan.score).

    The score is the one solve(plan) stores: the default constraints at their default
    weights.
    """

def build_random_instance(request_count: int, vehicle_count: int, seed: int = 0) -> PdpRoutePlan:
    """A randomly generated PDPTW instance, for demos and benchmarks."""

class SolverConfig:
    """The solver settings, by stage of the solve: ``construction``, ``stop``, ``perturbation``, ``strategies``, ``custom_moves``, ``moves``, ``selection``, ``acceptance``, ``ruin_recreate``, ``run``.

    Read and write a setting as ``config.<group>.<name>``, or give whole groups when making it:
    ``SolverConfig(stop={"time_limit_seconds": 10})``. See `optimaru._config`."""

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
        """Construction order: tightest window / largest demand first."""
        pair_heuristic: bool
        """Cheapest feasible insertion of complete pickup/dropoff pairs."""
        portfolio: str
        """The construction portfolio: "off" (default), "rotate" (start i of a multi-start
        run uses construction i mod n) or "best" (every start runs every registered
        construction and keeps the best). Without a registered construction it changes
        nothing as long as the construction finishes within the time limit (under a
        portfolio it stops there and places the rest without a scan: the result may
        leave elements unassigned or break hard constraints). See
        docs/build-extensions.md, "Constructions of your own"."""
        portfolio_seconds: float
        """"best": the wall time all constructions of a start may take together. 0 = a
        tenth of the time limit. "best" depends on the clock, so it is not reproducible for a
        seed; "rotate" is, as long as the construction finishes within the time limit."""

    construction: Construction
    """The first solution s0."""

    class Stop:
        """``config.stop``: When the search stops: the first limit reached."""

        time_limit_seconds: float
        step_limit: int
        unimproved_step_limit: int
        unimproved_time_limit_seconds: float
        target_score: tuple[int, int, int]
        """(hard, medium, soft): stop early once bestScore >= this. -(2**63) on
        medium or soft means no floor on the soft side (only hard is compared), so
        (0, -(2**63), -(2**63)) stops at the first feasible solution."""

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
        """Minimum node count for pair exchange; 0 forces it at every size."""
        pair_repair_probability: float
        pair_assignment_probability: float
        """Share of pair moves that drop a request into the pool or pull one back
        out — how the medium level is reachable at all."""
        bundle: bool
        """Move requests whose pickups follow each other on a route to another route
        together, or swap two such bundles between nearby routes."""
        bundle_max_requests: int
        """The most requests in one bundle, a group counting as one."""
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++: what `optimaru.moves.build` and `optimaru.moves.load`
        return. None by default. See docs/move-libraries.md."""
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1); the
        other moves share the rest as they would without a library."""

    custom_moves: CustomMoves
    """A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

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
        """LATE_ACCEPTANCE: 0 = auto: clamp(4 * len(nodes), 200, 1600) up to 60 nodes, 5 above."""
        entity_tabu_size: int
        """ENTITY_TABU: for how many steps a moved entity stays tabu (7 by default; >= 0)."""
        simulated_annealing_starting_temperature: tuple[int, float]
        """SIMULATED_ANNEALING's (hard, soft) starting temperature, cooling to 0 over the solve.
        (0, 0), the default, = auto: hard 0, soft = simulated_annealing_temperature_fraction x
        |start soft| (at least 1); the soft level alone, without the medium level of the
        unassigned requests."""
        simulated_annealing_temperature_fraction: float
        """The auto temperature's fraction of the start's soft level, without the medium level of
        the unassigned requests (0.01 by default; > 0)."""
        great_deluge_water_level_step: tuple[int, float]
        """GREAT_DELUGE: how much the (hard, soft) water level, which starts at the start's score,
        rises per step. (0, 0), the default, leaves it there: only moves that keep the score at or
        above the start's are taken. A soft amount you give here, like an explicit starting
        temperature, is on the scale the search compares in, where one unit of the medium level
        (a penalty minute of an unassigned request) counts 10^9: only the automatic temperature
        leaves the medium level out."""
        step_counting_hill_climbing_size: int
        """STEP_COUNTING_HILL_CLIMBING: the bar is reset to the current score every this many
        steps (400 by default; > 0)."""
        record_to_record_start_gap: float
        """RECORD_TO_RECORD_TRAVEL: the gap below the best score that is still accepted at the
        start of the solve, as a fraction of the start's |soft| (0.02 by default; >= 0). The
        medium level is included here, at 10^9 per unit: a start that leaves work unassigned
        widens the gap."""
        record_to_record_end_gap: float
        """RECORD_TO_RECORD_TRAVEL: the same gap at the end of the solve (0.0 by default; >= 0);
        the gap shrinks from the start gap to this one."""

    acceptance: Acceptance
    """Whether the candidate becomes the current solution."""

    class RuinRecreate:
        """``config.ruin_recreate``: The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

        pair_ruin: bool
        """Ruin whole requests, never half of one."""
        request_ruin: bool
        """Take a few requests out of their routes and reinsert each, pickup and
        dropoff together, at its cheapest feasible slot pair (in random order or by
        `ruin_recreate.regret_k`, with `ruin_recreate.blink_rate`). Requests waiting unassigned join the
        reinsertion."""
        request_ruin_max_requests: int
        """The most requests one application takes out (1 = a pair relocate with the
        best slot). Never more than two fifths of the plan's requests; a request of a
        group brings its whole group, which can take the count past that."""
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
        """Repair strategy: >= 2 uses regret-k insertion, 0/1 plain greedy."""
        blink_rate: float

    ruin_recreate: RuinRecreate
    """The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

    class Run:
        """``config.run``: Seeds, parallel starts and debugging aids."""

        random_seed: int
        parallel_solver_count: int
        """Independent parallel starts; the best final score wins."""
        full_assert: bool
        """Re-verify every incremental score against a full recompute after every
        move (a debugging aid; much slower)."""
        on_new_best: Callable[[int, Score], None] | None
        """Called with (step, score) on each new best, in the levels of the final plan.score."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Construction heuristic + local search + adaptive ruin & recreate, with
    request-level move and ruin operators. Solves IN PLACE: fills
    vehicle.node_indices, the unassigned pool, the derived fields and plan.score."""
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, plan: PdpRoutePlan) -> None:
        """Solve on the default constraints at their default weights, the vehicle limits,
        pinned stops and required vehicles included. Every parallel start has a set of its
        own."""
    def solve_with_constraints(self, plan: PdpRoutePlan, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.pickup_delivery.constraints). The given list replaces the default set;
        None keeps the default set. A name may be picked several times: each pick is
        its own instance with its own knobs, and the instances add up. plan.score and
        on_new_best report the three levels unfolded, so a soft total of 10^9 or more
        stays soft. With parallel_solver_count above 1 every start is scored by its own
        copy of the picks. profile_forbidden_request_cost is always on: a plan with
        forbidden requests is scored on it hard whether the list holds it or not (a soft or
        weight-0 pick of it scores beside the default instance). A plan with
        preferred requests needs profile_preferred_request_cost in the list: ValueError
        otherwise."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case):
    the nineteen per-vehicle constraints (vehicle_capacity_cost ... required_vehicle_cost,
    profile_forbidden_request_cost, profile_preferred_request_cost),
    then the five request-level globals (paired_request_cost, same_vehicle_cost,
    pickup_before_dropoff_cost, request_group_cost, unassigned_requests_cost).
    The same names optimaru.pickup_delivery.constraints uses."""

def constraint_costs(plan: PdpRoutePlan, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Per-constraint, per-unit **raw** costs — before weight/exponent/offset/level
    rounding. A unit is a vehicle (plus the unassigned pool as the last unit); a global
    constraint reports one cost. `optimaru.pickup_delivery.constraints.score()` takes these and
    produces a score:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "units": [...],
    "medium_fold": {"kind": "into_soft", "unit": 1e9}}}. None = the default
    constraints; a pick list (as for solve_with_constraints) scores exactly those
    picks (and profile_forbidden_request_cost on a plan with forbidden requests, which
    every solve scores), each entry carrying its pick's knobs, the k-th pick of a name keyed
    "<name>#<k>" from the second on. "units" (the per-vehicle constraints) lists the
    vehicle indices the constraint evaluates, so the literal offset (clip=False)
    charges every vehicle, an idle one included, and not the pool;
    required_vehicle_cost and squared_order_age_cost price the pool too and carry no
    "units" (every unit counts). The medium fold belongs to the domain, so EVERY entry
    carries it."""

def recommend_placements(
    plan: PdpRoutePlan, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a request (delivery) id, best first (optimaru._placements): "list" (a
    vehicle id; positions are the pickup's and the dropoff's, the pickup first) and "positions",
    "score", "score_change" and "constraints". Read-only. The unit is a request: its two stops go
    into one vehicle together and are taken out together; a request in a group of several is refused
    (ValueError) and skipped by explain_placements."""

def explain_placements(plan: PdpRoutePlan, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """Per placed one, the score with the element taken out (to the unassigned pool where there is
    one), by constraint; per unplaced one, its best place and "blocked_by". Read-only. The unit is a
    request: its two stops go into one vehicle together and are taken out together; a request in a
    group of several is refused (ValueError) and skipped by explain_placements."""

class ConstraintInfo(NamedTuple):
    """One constraint-catalog row, read off the C++ default assembly."""

    name: str
    default_level: Literal["hard", "medium", "soft"]
    default_weight: float
    level_flippable: bool
    reward: bool
    default_enabled: bool

def constraint_info() -> list[ConstraintInfo]:
    """The constraint catalog, in list_constraints() order: the default level and
    weight of each constraint (unassigned_requests_cost is medium at weight 1 in
    medium units; pinned_stops_cost hard at 1e12; the coupling constraints,
    required_vehicle_cost and request_group_cost hard at 1000). All flippable, none
    a reward;
    default_enabled is False for the opt-in weight-0 objectives
    (travel_distance_cost, enclosing_circle_radius_cost, route_duration_cost,
    latency_cost, squared_order_age_cost).

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
