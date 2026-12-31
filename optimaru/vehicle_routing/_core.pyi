"""Type stubs of the vehicle-routing C++ solver.

Times are integer seconds from a common day start. The decision is each vehicle's `visit_indices`, its route in
order; a visit in no route is unassigned. Scores are hard / medium / soft, compared in that order. Medium is the
penalty minutes of the unassigned visits, which the engine folds into soft as medium * 10^9.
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
    @property
    def index(self) -> int:
        """Row and column in the travel matrices; set by VehicleRoutePlan."""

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
    """The visits of a group ride one vehicle together, or all stay unassigned (visit_group_cost). -1 = no group."""
    after_visit_indices: list[int]
    """The visits of its group served before this one (visit_order_cost), as indices into VehicleRoutePlan.visits.
    Assign a whole list: appending to the value read changes a copy.
    """
    time_windows: list[tuple[int, int]]
    """Several (start, end) windows in time order, not overlapping, instead of the one [min_start_time,
    max_end_time] (empty, the default). Arrival waits for the first window whose end it can still meet (arrival
    + service <= end); a visit that meets none is late against the last (max_end_time_cost). Constructing the
    visit, and every solve, sets min_start_time and max_end_time to the first start and the last end. Assign a
    whole list.
    """
    demands: list[int]
    """Demand per extra capacity dimension (`Vehicle.capacities`, vehicle_capacities_cost); a missing entry is 0.
    Assign a whole list.
    """
    pickup_visit_index: int
    """Where this visit's load (`demand` and `demands`) is picked up: the index of one of its
    `after_visit_indices`; -1 (the default) = at the depot. On a plan with such a visit the capacity costs count
    the most a route carries at any one point, instead of its summed demand.
    """
    reload: bool
    """A reload stop: the vehicle unloads what it carries from the depot and takes on the depot loads of the visits
    up to its next reload stop (or the end of the route), so a route makes one more trip per reload stop. The
    capacity costs then count the most a route carries at any one point.

    A reload stop has no demand, no demands, no group, no `after_visit_indices` and no pickup. It does not count
    toward `Vehicle.max_stops`, and in no route it costs nothing unless `unassigned_penalty_minutes` says
    otherwise. Its service duration is the time to load.
    """
    backhaul: bool
    """A collection: its load (`demand` and `demands`) is picked up here and carried to the end of its trip (the
    end depot, the next reload stop, or the last stop of an open route). The capacity costs then count the most
    a route carries at any one point. It is no reload stop, has no pickup and is no other visit's pickup. On a
    vehicle with `backhauls_last` it comes after the deliveries of its trip (backhaul_order_cost).
    """
    def unassigned_penalty(self) -> int: ...
    @property
    def vehicle_index(self) -> int:
        """Derived: the serving vehicle (-1 = unassigned)."""
    @property
    def arrival_time(self) -> int:
        """Derived: arrival in seconds (-1 = unassigned)."""

class ProfileVisits:
    """The visits one kind of vehicle may not serve (profile_forbidden_visit_cost) and those it is preferred for
    (profile_preferred_visit_cost). A vehicle names its entry with `Vehicle.profile_visits_index`. Both lists
    hold indices into `VehicleRoutePlan.visits` in strictly increasing order, none in both.
    """
    def __init__(self, forbidden_visit_indices: list[int] = ..., preferred_visit_indices: list[int] = ...) -> None: ...
    forbidden_visit_indices: list[int]
    preferred_visit_indices: list[int]

class Break:
    """A driver's break: starts between earliest_start and latest_start (seconds from the day start) and lasts
    duration seconds. See `Vehicle.breaks`.
    """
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
    """Where the route starts. Vehicles of one depot should share its index: the search skips equivalent idle
    vehicles by comparing it.
    """
    end_location_index: int
    """Where the route ends; -1 (the default) = open: no leg after the last stop is driven or timed."""
    profile_index: int
    """Which of the plan's matrices the vehicle drives on."""
    profile_visits_index: int
    """The entry of `VehicleRoutePlan.profile_visits` that says what the vehicle may serve; -1 (the default) =
    none.
    """
    departure_time: int
    max_travel_time: int
    max_route_duration: int
    max_end_time: int
    max_stops: int
    min_load_ratio: float
    fixed_cost: float
    max_route_radius_meters: float
    unit_distance_cost: float
    """What one driving meter costs in travel_distance_cost (1.0). The reported meters stay meters."""
    visit_indices: list[int]
    """The decision: the route, as indices into visits."""
    capacities: list[int]
    """Extra capacity dimensions (weight, volume, ...) against `Visit.demands` (vehicle_capacities_cost). Every
    vehicle of a plan lists as many. Assign a whole list.
    """
    breaks: list[Break]
    """The driver's breaks in the order they are taken (earliest_start never decreases). A break is taken while
    waiting at the next visit when it fits there whole, after that visit when it can still start in its window
    there, otherwise before driving the leg, which delays the arrivals behind it. One whose earliest_start is at
    or after the route's end is not taken; one that starts after its latest_start costs vehicle_break_cost.
    Assign a whole list.
    """
    backhauls_last: bool
    """A rear-loaded vehicle: in each trip its backhaul visits come after the visits that deliver a depot load
    (backhaul_order_cost). False (the default) mixes them.
    """
    @property
    def break_start_times(self) -> list[int]:
        """Derived: when each break starts; -1 = not taken."""
    @property
    def break_positions(self) -> list[int]:
        """Derived: how many of the route's visits come before each break; -1 = not taken."""

class VehicleRoutePlan:
    """The problem and its routes.

    Constructing it assigns the location indices and takes one driving-seconds and one driving-meters matrix per
    profile, as many profiles as the longer list holds (at least one). A matrix that is None or missing is
    computed from the coordinates (haversine). `profile_visits` lists what each kind of vehicle may not serve or
    is preferred for; an index out of range, a list out of order or a visit in both lists raises ValueError.
    """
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
    """The visits in no route, filled by solve()."""
    @property
    def score(self) -> Score: ...
    @property
    def profile_count(self) -> int: ...
    def driving_time(self, from_location: int, to_location: int, profile: int = 0) -> int:
        """Driving seconds between two location indices in a profile."""
    def driving_distance(self, from_location: int, to_location: int, profile: int = 0) -> int:
        """Driving meters between two location indices in a profile."""
    def routes(self) -> dict[str, list[str]]:
        """Vehicle id -> ordered visit ids."""
    def unassigned_visit_ids(self) -> list[str]:
        """The ids of the unassigned visits."""
    def rebuild_unassigned_pool(self) -> None:
        """Recompute unassigned_visit_indices from the current routes."""

def calculate_score(plan: VehicleRoutePlan) -> Score:
    """Recompute the derived fields and the score at the default constraints, also stored in plan.score."""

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
        """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
        docs/move-libraries.md.
        """
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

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
        """LATE_ACCEPTANCE: 0 = auto, clamp(60000 // len(visits), 100, 400)."""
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
        an explicit starting temperature, one medium unit (a penalty minute of an unassigned visit) counts 10^9
        on soft.
        """
        step_counting_hill_climbing_size: int
        """STEP_COUNTING_HILL_CLIMBING: the bar is reset to the current score every this many steps (400; > 0)."""
        record_to_record_start_gap: float
        """RECORD_TO_RECORD_TRAVEL: the gap below the best score still accepted at the start of the solve, as a
        fraction of the start's |soft| (0.02; >= 0). Medium counts here at 10^9 per unit, so a start that leaves
        visits unassigned widens the gap.
        """
        record_to_record_end_gap: float
        """RECORD_TO_RECORD_TRAVEL: the gap at the end of the solve (0.0 by default; >= 0)."""
        adaptive_penalty: bool
        """Whether the search may pass through plans that break a hard constraint, at a price that keeps about half of
        the candidates feasible (off by default). It begins once a plan leaves no visit out. The plan returned is
        still the best one, hard before soft.
        """

    acceptance: Acceptance
    """Whether the candidate becomes the current solution."""

    class RuinRecreate:
        """``config.ruin_recreate``: The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

        group_ruin: bool
        """Takes a visit group out, alone or with a few more visits, and puts each unit back whole at its cheapest
        feasible place. Only used on a plan with groups.
        """
        group_ruin_max_visits: int
        """The most visits it takes out beside its first group (>= 0)."""
        selection_type: OperatorSelectionType
        operator_decay: float
        rewards: list[float]
        """Four rewards, indexed NEW_BEST / BETTER / ACCEPTED / REJECTED."""
        selection_segment_length: int
        selection_alpha: float
        sisr_ruin: bool
        """SISR substring removal (Christiaens & Vanden Berghe)."""
        route_ruin: bool
        """Whole-route removal, the only ruin that can free a vehicle."""
        sisr_max_string_removals: int
        sisr_max_string_size: int
        regret_k: int
        """Repair: >= 2 = regret-k insertion, 0 or 1 = greedy."""
        blink_rate: float
        """The probability that the SISR repair skips a candidate place."""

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
        """Called with (steps, best score) on every new best solution. The score has the levels of plan.score."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Cheapest insertion, then local search with adaptive ruin and recreate (ALNS). Solves in place: fills
    vehicle.visit_indices, the unassigned visits, the derived fields and plan.score.
    """
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, plan: VehicleRoutePlan) -> None:
        """Solve on the default constraints."""
    def solve_with_constraints(self, plan: VehicleRoutePlan, constraints: Iterable[Any] | None = ...) -> None:
        """Solve on a chosen constraint list (see optimaru.vehicle_routing.constraints); None = the defaults.

        A name may be picked several times: each pick has its own knobs, and the picks add up.
        profile_forbidden_visit_cost is always scored hard on a plan with forbidden visits, at its defaults
        unless the list has a hard instance. A plan with preferred visits needs profile_preferred_visit_cost in
        the list (ValueError otherwise).
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order: per vehicle first, then the two globals (visit_group_cost,
    unassigned_visits_cost).
    """

def constraint_costs(plan: VehicleRoutePlan, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "units": [...], "medium_fold": {"kind": "into_soft", "unit":
    1e9}}}.

    "costs" has one entry per vehicle plus a last one for the unassigned visits (always 0), or one total for a
    global constraint. "units" (not on the globals) lists the vehicles the constraint evaluates: all of them,
    except that vehicle_capacities_cost and vehicle_break_cost evaluate only those that list capacities or
    breaks. "medium_fold" is on every entry.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>"; a plan with forbidden visits also gets
    profile_forbidden_visit_cost, as in a solve. `optimaru.vehicle_routing.constraints.score()` turns it into a
    score.
    """

def recommend_placements(
    plan: VehicleRoutePlan, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a visit id, best first: "list" (a vehicle id), "positions", "score",
    "score_change" and "constraints". Read-only. A visit in a group of several is refused (ValueError).
    """

def explain_placements(plan: VehicleRoutePlan, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """What each routed visit costs, by constraint (the score with it unassigned), and for each unassigned one its
    best place and "blocked_by". Read-only. Visits in a group of several are skipped: their group moves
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
