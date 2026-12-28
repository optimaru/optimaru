"""Type stubs for `optimaru.vehicle_routing._core` — the vehicle-routing C++ solver.

Times are integer seconds from a common day start. Each vehicle's ordered
`visit_indices` (its route) is the decision; a visit in no route is
unassigned.

Score (hard / medium / soft, lexicographic), at the default weights: hard =
capacity excess + time-window lateness (0 = feasible), medium = -(penalty
minutes of unassigned visits), folded into the engine's soft as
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
    @property
    def index(self) -> int:
        """Row/column into the driving-time matrix; set by VehicleRoutePlan."""

class Visit:
    """One customer stop (demand, time window, service)."""
    def __init__(
        self,
        id: str,
        name: str,
        location_index: int,
        demand: int,
        min_start_time: int,
        max_end_time: int,
        service_duration: int,
        unassigned_penalty_minutes: int = -1,
        group_index: int = -1,
        after_visit_indices: list[int] = ...,
        time_windows: list[tuple[int, int]] = ...,
        demands: list[int] = ...,
        pickup_visit_index: int = -1,
        reload: bool = False,
        backhaul: bool = False,
    ) -> None: ...
    id: str
    name: str
    location_index: int
    demand: int
    min_start_time: int
    max_end_time: int
    service_duration: int
    unassigned_penalty_minutes: int
    group_index: int
    """The group this visit travels in; -1 == none. The visits that share a group
    ride one vehicle together, or all wait (visit_group_cost)."""
    after_visit_indices: list[int]
    """Indices into VehicleRoutePlan.visits of the visits of its group this one is
    served after on the route (visit_order_cost). Read the whole list and assign a
    whole list: appending to the value read changes a copy."""
    time_windows: list[tuple[int, int]]
    """Several (start, end) windows in time order, not overlapping, instead of the one
    [min_start_time, max_end_time]; empty (the default) for that one. Arrival waits for
    the first window whose end it can still meet (arrival + service <= end); a visit
    that meets none is late against the last (max_end_time_cost). Constructing the
    visit, and every solve, sets min_start_time and max_end_time to the first start
    and the last end. Assign a whole list."""
    demands: list[int]
    """Demand in each extra capacity dimension (`Vehicle.capacities`,
    vehicle_capacities_cost); a dimension past the end of the list is 0. Assign a whole
    list."""
    pickup_visit_index: int
    """Index into VehicleRoutePlan.visits of the visit of its group where this visit's
    load (`demand` and `demands`) is picked up, one of `after_visit_indices`; -1 (the
    default) when it is loaded at the depot. On a plan with such a visit the capacity
    costs hold the most a route carries at any one point instead of its summed demand."""
    reload: bool
    """A reload stop: the vehicle unloads what it carries from the depot and takes on the
    depot loads of the visits up to its next reload stop (or the end of the route), so a
    route makes one trip more per reload stop it holds. The capacity costs then hold the
    most a route carries at any one point, which is per trip. A reload stop has no demand,
    no demands, no group, no `after_visit_indices` and no pickup; it does not count
    toward `Vehicle.max_stops`, and left off every route it costs nothing unless
    `unassigned_penalty_minutes` says otherwise. Its service duration is the time to load."""
    backhaul: bool
    """A backhaul (collection) visit: its load (`demand` and `demands`) is picked up here and
    carried to the end of its trip (the end depot, the next reload stop, or the last stop of
    an open route). The capacity costs then hold the most a route carries at any one point.
    A backhaul visit is no reload stop, has no pickup and is no other visit's pickup. On a
    vehicle with `backhauls_last` it comes after the deliveries of its trip
    (backhaul_order_cost)."""
    def unassigned_penalty(self) -> int: ...
    @property
    def vehicle_index(self) -> int:
        """Derived: index of the serving vehicle; -1 == unassigned."""
    @property
    def arrival_time(self) -> int:
        """Derived: arrival seconds; -1 == unassigned."""

class ProfileVisits:
    """What one kind of vehicle may serve: the visits it may not
    (profile_forbidden_visit_cost) and those it is preferred for
    (profile_preferred_visit_cost). A vehicle names its entry with
    `Vehicle.profile_visits_index`. Both lists hold indices into
    `VehicleRoutePlan.visits` in strictly increasing order, none in both."""
    def __init__(self, forbidden_visit_indices: list[int] = ..., preferred_visit_indices: list[int] = ...) -> None: ...
    forbidden_visit_indices: list[int]
    preferred_visit_indices: list[int]

class Break:
    """A driver's break: it starts between earliest_start and latest_start (seconds from the
    day start) and lasts duration seconds. See `Vehicle.breaks`."""
    def __init__(self, earliest_start: int, latest_start: int, duration: int) -> None: ...
    earliest_start: int
    latest_start: int
    duration: int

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
        profile_visits_index: int = -1,
        capacities: list[int] = ...,
        breaks: list[Break] = ...,
        unit_distance_cost: float = 1.0,
        backhauls_last: bool = False,
    ) -> None: ...
    id: str
    capacity: int
    start_location_index: int
    """Where the route starts. Vehicles of one depot should share its location
    index: the operators that skip equivalent idle vehicles compare indices."""
    end_location_index: int
    """Where the route ends; -1 (the default) leaves the route open at its last
    stop: no closing leg is driven or timed."""
    profile_index: int
    """Which of the plan's matrices the vehicle drives on."""
    profile_visits_index: int
    """Which entry of `VehicleRoutePlan.profile_visits` says what the vehicle may
    serve; -1 (the default) for none."""
    departure_time: int
    max_travel_time: int
    max_route_duration: int
    max_end_time: int
    max_stops: int
    min_load_ratio: float
    fixed_cost: float
    max_route_radius_meters: float
    unit_distance_cost: float
    """What one driving meter of this vehicle costs in travel_distance_cost: its raw cost
    is the route's meters times this (1.0, the default, counts the meters themselves).
    The reported driving meters stay meters."""
    visit_indices: list[int]
    """The decision: the ordered route (indices into visits)."""
    capacities: list[int]
    """Extra capacity dimensions (weight, volume, ...) beside `capacity`, against
    `Visit.demands` (vehicle_capacities_cost). Every vehicle of a plan lists as many.
    Assign a whole list."""
    breaks: list[Break]
    """The driver's breaks, in the order they are taken (earliest_start never decreases).
    A break goes on a leg of the route: while waiting at the next visit when it fits there
    whole, after that visit when it can still start in its window there, otherwise before
    driving the leg, which moves the arrivals behind it. A break whose earliest_start
    comes at or after the route's end is not taken; one that starts after its
    latest_start costs vehicle_break_cost. Assign a whole list."""
    backhauls_last: bool
    """A rear-loaded vehicle: in each trip its backhaul visits (`Visit.backhaul`) come
    after the visits that deliver a depot load (backhaul_order_cost). False (the default)
    mixes them."""
    @property
    def break_start_times(self) -> list[int]:
        """Derived: per break, when it starts; -1 when the route does not take it."""
    @property
    def break_positions(self) -> list[int]:
        """Derived: per break, how many of the route's visits come before it; -1 when the
        route does not take it."""

class VehicleRoutePlan:
    """The problem and its routes. Constructing it assigns location indices and
    takes one driving-seconds and one driving-meters matrix per profile: as many
    profiles as the longer list holds (one at least); a matrix not given (None,
    or past the end of its list) is the haversine fallback. `profile_visits` lists
    what each kind of vehicle may not serve or is preferred for (ValueError for an
    index out of range, a list out of order, a visit in both lists)."""
    def __init__(
        self,
        name: str,
        locations: list[Location],
        vehicles: list[Vehicle],
        visits: list[Visit],
        durations: list[list[list[int]] | None] | None = None,
        distances: list[list[list[int]] | None] | None = None,
        profile_visits: list[ProfileVisits] = ...,
    ) -> None: ...
    @property
    def name(self) -> str: ...
    @property
    def locations(self) -> list[Location]: ...
    vehicles: list[Vehicle]
    @property
    def visits(self) -> list[Visit]: ...
    @property
    def profile_visits(self) -> list[ProfileVisits]: ...
    unassigned_visit_indices: list[int]
    """The unassigned pool: visits the solver chose not to route. Filled by
    solve(); penalized on the medium score level."""
    @property
    def score(self) -> Score: ...
    @property
    def profile_count(self) -> int: ...
    def driving_time(self, from_location: int, to_location: int, profile: int = 0) -> int:
        """Driving seconds between two location indices in a profile."""
    def driving_distance(self, from_location: int, to_location: int, profile: int = 0) -> int:
        """Driving meters between two location indices in a profile."""
    def routes(self) -> dict[str, list[str]]:
        """Vehicle id -> ordered visit ids (convenience view)."""
    def unassigned_visit_ids(self) -> list[str]:
        """Ids of the visits left unassigned (convenience view)."""
    def rebuild_unassigned_pool(self) -> None:
        """Recompute unassigned_visit_indices from the current routes."""

def calculate_score(plan: VehicleRoutePlan) -> Score:
    """Recompute the derived fields and the score (also stores plan.score).

    The score is the one solve(plan) stores: the default constraints
    (optimaru.vehicle_routing.constraints.get_constraints()).
    """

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
        """Construction heuristic order: tightest time window and largest demand
        first (True), or plain input order (False)."""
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
        granular_descent: bool
        granular_descent_max_segment: int
        granular_descent_candidate_routes: int
        route_elimination_weight: float
        route_elimination_max_size: int
        ejection_chain_weight: float
        ejection_chain_max_steps: int
        ejection_chain_candidate_lists: int
        ejection_chain_max_evaluations: int
        iterated_local_search_weight: float
        iterated_local_search_min_ruin: int
        iterated_local_search_max_ruin: int
        iterated_local_search_max_segment: int
        iterated_local_search_max_evaluations: int
        iterated_local_search_near: bool

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: your own moves in C++ (`optimaru.moves`), by their share of all steps."""

        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++: what `optimaru.moves.build` and `optimaru.moves.load`
        return. None by default. See docs/move-libraries.md."""
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1); the
        other moves share the rest as they would without a library."""

    custom_moves: CustomMoves
    """A step's move: your own moves in C++ (`optimaru.moves`), by their share of all steps."""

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
        driving_time_nearby_wait_weight: float
        driving_time_nearby_late_weight: float

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        rule: AcceptorType
        late_acceptance_size: int
        """LATE_ACCEPTANCE: 0 = auto: clamp(60000 // len(visits), 100, 400) — shorter for
        larger instances, keeping the acceptance horizon roughly constant in wall-time."""
        entity_tabu_size: int
        """ENTITY_TABU: for how many steps a moved entity stays tabu (7 by default; >= 0)."""
        simulated_annealing_starting_temperature: tuple[int, float]
        """SIMULATED_ANNEALING's (hard, soft) starting temperature, cooling to 0 over the solve.
        (0, 0), the default, = auto: hard 0, soft = simulated_annealing_temperature_fraction x
        |start soft| (at least 1); the soft level alone, without the medium level of the
        unassigned visits."""
        simulated_annealing_temperature_fraction: float
        """The auto temperature's fraction of the start's soft level, without the medium level of
        the unassigned visits (0.01 by default; > 0)."""
        great_deluge_water_level_step: tuple[int, float]
        """GREAT_DELUGE: how much the (hard, soft) water level, which starts at the start's score,
        rises per step. (0, 0), the default, leaves it there: only moves that keep the score at or
        above the start's are taken. A soft amount you give here, like an explicit starting
        temperature, is on the scale the search compares in, where one unit of the medium level
        (a penalty minute of an unassigned visit) counts 10^9: only the automatic temperature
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

        group_ruin: bool
        """The group operator: takes a visit group out, alone or with a few more
        visits, and puts each unit back whole at its cheapest feasible place. Only
        registered for a plan with groups."""
        group_ruin_max_visits: int
        """The most visits the group operator takes out beside its first group (0 or
        more)."""
        selection_type: OperatorSelectionType
        operator_decay: float
        rewards: list[float]
        """Four rewards, indexed NEW_BEST / BETTER / ACCEPTED / REJECTED."""
        selection_segment_length: int
        selection_alpha: float
        sisr_ruin: bool
        """SISR substring removal (Christiaens & Vanden Berghe)."""
        route_ruin: bool
        """Whole-route removal — the only ruin that can free up a vehicle."""
        sisr_max_string_removals: int
        sisr_max_string_size: int
        regret_k: int
        """Repair strategy: >= 2 uses regret-k insertion, 0/1 plain greedy."""
        blink_rate: float
        """SISR blinking: probability of skipping a candidate placement."""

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
        """Progress callback (steps, best score). The score has the same three
        levels as the final plan.score: both come from the hard / medium / soft
        totals of the constraints the solve scores (the default ones for solve,
        the chosen ones for solve_with_constraints), so a soft total of 10^9 or
        more stays on soft instead of spilling into medium."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Construction heuristic + local search + adaptive ruin & recreate
    (ALNS). Solves IN PLACE: fills vehicle.visit_indices, the unassigned
    pool, the derived fields and plan.score."""
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, plan: VehicleRoutePlan) -> None:
        """Solve on the default constraints (optimaru.vehicle_routing.constraints.
        get_constraints()), which price every vehicle limit, visit group, profile visit
        list, time window, break and capacity dimension the plan sets. Every parallel
        start scores on a set of its own."""
    def solve_with_constraints(self, plan: VehicleRoutePlan, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.vehicle_routing.constraints). The given list replaces the default set;
        None keeps the default set. A name may be picked several times: each pick is
        its own instance with its own knobs, and the instances add up. With
        parallel_solver_count above 1 every start is scored by its own copy of the picks.
        profile_forbidden_visit_cost is always on: a plan with forbidden visits is scored
        on it hard whether the list holds it or not (a soft or weight-0 pick of it scores
        beside the default instance). A plan with preferred visits needs
        profile_preferred_visit_cost in the list: ValueError otherwise."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case):
    the twenty per-vehicle constraints (vehicle_capacity_cost ... vehicle_fixed_cost,
    visit_order_cost, backhaul_order_cost, profile_forbidden_visit_cost,
    profile_preferred_visit_cost), then
    the two globals (visit_group_cost, unassigned_visits_cost).
    The same names optimaru.vehicle_routing.constraints uses."""

def constraint_costs(plan: VehicleRoutePlan, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Per-constraint, per-unit **raw** costs — before weight/exponent/offset/level
    rounding. A unit is a vehicle (plus the unassigned pool as the last cell, always 0);
    a global constraint reports one cost. `optimaru.vehicle_routing.constraints.score()` takes these
    and produces a score:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "units": [...],
    "medium_fold": {"kind": "into_soft", "unit": 1e9}}}. None = the default
    constraints; a pick list (as for solve_with_constraints) scores exactly those
    picks (and profile_forbidden_visit_cost on a plan with forbidden visits, which every
    solve scores), each entry carrying its pick's knobs, the k-th pick of a name keyed
    "<name>#<k>" from the second on. "units" (the per-vehicle constraints only) lists
    the vehicle indices the constraint evaluates, so the literal offset (clip=False)
    charges every vehicle, an idle one included, and not the pool (vehicle_capacities_cost
    and vehicle_break_cost list only the vehicles that list capacities or breaks). The medium fold
    belongs to the domain, so EVERY entry carries it."""

def recommend_placements(
    plan: VehicleRoutePlan, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a visit id, best first (optimaru._placements): "list" (a vehicle id)
    and "positions", "score", "score_change" and "constraints". Read-only. A visit in a group of
    several is refused (ValueError) and skipped by explain_placements: its group moves together."""

def explain_placements(plan: VehicleRoutePlan, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """Per placed one, the score with the element taken out (to the unassigned pool where there is
    one), by constraint; per unplaced one, its best place and "blocked_by". Read-only. A visit in a
    group of several is refused (ValueError) and skipped by explain_placements: its group moves
    together."""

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
    weight of each constraint (unassigned_visits_cost is medium at weight 1 in
    medium units; the route policies, vehicle_capacities_cost and vehicle_break_cost hard
    at 1; visit_group_cost,
    visit_order_cost and backhaul_order_cost hard at 1000; travel_time_cost,
    min_capacity_utilization_cost and vehicle_fixed_cost soft at 1). All
    flippable, none a reward; default_enabled is False for the opt-in weight-0
    objectives (travel_distance_cost, enclosing_circle_radius_cost, route_duration_cost,
    latency_cost).

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
