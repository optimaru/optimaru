"""Type stubs for `optimaru.facility_location._core` — the facility-location C++
solver.

The problem object holds the solution: each consumer's `facility` (an index
into `problem.facilities`, -1 == unassigned) is the single assignment-shape decision
variable.

Score (hard/soft, lexicographic), at the default weights: hard =
-(over-capacity demand summed over used facilities), soft = -(2 * used
facilities' setup cost + 6 * consumer->facility meters). The weights are the
C++ components' defaults (constraint_info()); the problem carries none.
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
        """True when hard >= 0: no hard constraint is violated."""

class Location:
    def __init__(self, latitude: float, longitude: float) -> None: ...
    latitude: float
    longitude: float
    def distance_to(self, other: Location) -> int:
        """Meters: ceil(Euclidean degree distance * 111 km)."""

class Facility:
    """Problem fact: a candidate facility with a setup cost and capacity."""

    def __init__(self, id: str, location: Location, setup_cost: int, capacity: int) -> None: ...
    id: str
    location: Location
    setup_cost: int
    capacity: int

class Consumer:
    """Demand served by exactly one facility."""

    def __init__(self, id: str, location: Location, demand: int, distance_weight: float = 1.0) -> None: ...
    id: str
    location: Location
    demand: int
    distance_weight: float
    """What one meter of this consumer's distance costs in distance_from_facility_cost (default 1):
    a volume or a number of trips per period makes that cost volume x distance. Finite, >= 0."""
    facility: int
    """The decision variable: index into problem.facilities; -1 == unassigned."""
    def is_assigned(self) -> bool: ...

class FacilityLocationProblem:
    """Problem and solution in one object. NOTE: `facilities` / `consumers` element access
    returns copies; use set_assignment for bulk facility writes. `distances` returns a copy:
    assign the whole matrix. Every score and solve reads the inputs as they are then.
    Every facility and every consumer needs an id of its own: scoring and solving raise
    ValueError for two facilities or two consumers with one id."""

    def __init__(
        self,
        facilities: list[Facility],
        consumers: list[Consumer],
        south_west_corner: Location = ...,
        north_east_corner: Location = ...,
        distances: list[list[int]] = ...,
    ) -> None: ...
    facilities: list[Facility]
    consumers: list[Consumer]
    south_west_corner: Location
    north_east_corner: Location
    distances: list[list[int]]
    """Consumer-to-facility meters, consumer-major (`distances[consumer][facility]`), such as road
    distances; empty (the default) uses `Location.distance_to`. When given it must be
    consumer_count x facility_count with values in 0..2^53: scoring, solving and
    `total_distance_meters()` raise ValueError otherwise. The getter returns a copy; assign the
    whole matrix back. A distance x `distance_weight` above 2^53, or weighted distances that can
    sum above it, are refused the same way."""
    @property
    def score(self) -> Score: ...
    def facility_count(self) -> int: ...
    def consumer_count(self) -> int: ...
    def total_cost(self) -> int:
        """Setup cost of the used facilities."""
    def potential_cost(self) -> int:
        """Setup cost of every facility."""
    def total_distance_meters(self) -> int:
        """Total consumer->facility distance in meters (from `distances` when given), unweighted."""
    def used_facility_count(self) -> int: ...
    def assignment(self) -> list[int]:
        """The current facility index per consumer (-1 == unassigned)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Bulk write of the decision variable."""

def calculate_score(problem: FacilityLocationProblem) -> Score:
    """Full recompute of the score (also stores problem.score)."""

class SolverConfig:
    """The solver settings, by stage of the solve: ``stop``, ``perturbation``, ``strategies``, ``custom_moves``, ``moves``, ``selection``, ``acceptance``, ``ruin_recreate``, ``run``.

    Read and write a setting as ``config.<group>.<name>``, or give whole groups when making it:
    ``SolverConfig(stop={"time_limit_seconds": 10})``. See `optimaru._config`."""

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
        unimproved_time_limit_seconds: float
        step_limit: int
        unimproved_step_limit: int
        target_score: tuple[int, float]
        """(hard, soft): stop early once bestScore >= this. (0, -inf) stops at
        the first feasible solution."""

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
        """Destroy-and-repair as an ordinary acceptor-judged move (the engine's
        strategies.ruin_recreate_weight); one such move costs ~ruinCount * facility
        count score evaluations. 0 = off."""
        ruin_recreate_max_ruin: int
        descent_weight: float
        """Assignment-shape best-improvement descent strategy: probability a step runs a
        full nearby-pair descent (~2 * facility count evaluations per sweep)
        instead of one sampled move. 0 = off."""

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        share: float
        """Share of the steps the built-in strategies leave that may draw one of the macro moves (CloseFacilityMove,
        SwapFacilityMove, ResiteFacilitiesMove) instead of a change or a swap; 1 = all of them, divided equally
        between each move and the small moves together."""
        close_facility: bool
        """Enable the facility-closing macro move: it empties one used facility in
        a single step, the only way past the setup-cost step function."""
        close_facility_keep: int
        """How far down a consumer's distance-ordered facility list the macro moves
        look for a new home for the consumers of a facility they close. 0 switches
        close_facility, swap_facility and resite_facility off."""
        close_facility_migrate_probability: float
        """Probability that an emptied facility's consumers migrate together to one
        alternative site instead of being redistributed over the open ones."""
        swap_facility: bool
        """Enable SwapFacilityMove: open a closed facility and close the one that serves its
        surroundings in a single step; the closed one's consumers go to their nearest facility with
        room, and the facilities with room take the consumers nearer to them. Without it the search
        keeps the facilities it first settles on."""
        open_facility: bool
        """Enable OpenFacilityMove (default False): open a closed facility and let it take the
        consumers nearer to it than to their facility while it has room, then let the facilities
        that gave consumers away take theirs. No facility closes in the move, so it reaches a
        solution with one facility more. Off by default: resite_facility does that too, and settles
        who goes where afterwards."""
        resite_facility: bool
        """Enable ResiteFacilitiesMove: open and close up to two facilities each around one consumer,
        then let consumers move and trade places while the distance falls, so that a set of sites is
        judged by a good assignment."""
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

        change_weight: float
        swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        nearby_probability: float
        """Bias swap partners (and the LNS related ruin) toward geographically
        close consumers with this probability. 0 = off (uniform-random)."""
        nearby_size: int
        value_recommender_probability: float
        """Probability that a change move draws the consumer's new facility from
        its value_recommender_keep nearest facilities instead of uniformly."""
        value_recommender_keep: int

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = auto: clamp(8 * consumer count, 400, 3200). The first stage's length: the search restarts with
        a doubled history when it stalls and the next stage fits in the budget. A solve that starts
        from a given solution keeps this one length.
        The automatic length ends on a descent, which takes the last tenth of the limit; one of your own does not."""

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
    """Construction heuristic + Late Acceptance local search (+ adaptive
    ruin-and-recreate). Solves IN PLACE: fills consumer.facility and
    problem.score."""

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, problem: FacilityLocationProblem) -> None: ...
    def solve_with_constraints(self, problem: FacilityLocationProblem, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.facility_location.constraints). The given list replaces the default set; None
        keeps the default set. A name may be picked several times: each pick is its own
        instance with its own knobs, and the instances add up."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case):
    facility_capacity_cost, facility_setup_cost, distance_from_facility_cost.
    The same names optimaru.facility_location.constraints uses."""

def constraint_costs(
    problem: FacilityLocationProblem, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw per-facility cost of every constraint, before weight/exponent/offset/level:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}. None = the default constraints;
    a pick list (as for solve) scores exactly those picks, each entry carrying its
    pick's knobs, the k-th pick of a name keyed "<name>#<k>" from the second on.
    optimaru.facility_location.constraints.score() turns it into a score. (A domain with a
    medium level adds "medium_fold" to every entry, a scoped constraint its evaluated
    "units".)"""

def recommend_placements(
    problem: FacilityLocationProblem, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a consumer id, best first (optimaru._placements): "value" (a facility
    id), "score", "score_change" and "constraints". Read-only."""

def explain_placements(problem: FacilityLocationProblem, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """Per placed one, the score with the entity moved to its best other value ("alternative"), by
    constraint; per unplaced one, its best place and "blocked_by". Read-only."""

class ConstraintInfo(NamedTuple):
    """One constraint-catalog row, read off the C++ default assembly."""

    name: str
    default_level: Literal["hard", "medium", "soft"]
    default_weight: float
    level_flippable: bool
    reward: bool
    default_enabled: bool

def constraint_info() -> list[ConstraintInfo]:
    """The constraint catalog, in list_constraints() order:
    facility_capacity_cost (hard, 1), facility_setup_cost (soft, 2),
    distance_from_facility_cost (soft, 6); all flippable, none a reward, all
    scored by default (default_enabled).

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
