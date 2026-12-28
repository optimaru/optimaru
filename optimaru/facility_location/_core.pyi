"""Type stubs of the facility-location C++ solver.

The problem object holds the solution: each consumer's `facility`, an index into `problem.facilities` (-1 =
unassigned).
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

class Location:
    def __init__(self, latitude: float, longitude: float) -> None: ...
    latitude: float
    longitude: float
    def distance_to(self, other: Location) -> int:
        """Meters: the Euclidean distance in degrees x 111 km, rounded up."""

class Facility:
    """A candidate site with a setup cost and a capacity."""

    def __init__(self, id: str, location: Location, setup_cost: int, capacity: int) -> None: ...
    id: str
    location: Location
    setup_cost: int
    capacity: int

class Consumer:
    def __init__(self, id: str, location: Location, demand: int, distance_weight: float = 1.0) -> None: ...
    id: str
    location: Location
    demand: int
    distance_weight: float
    """What one meter of this consumer's distance costs in distance_from_facility_cost (1), for example a volume or
    trips per period. Finite, >= 0.
    """
    facility: int
    """The decision: an index into problem.facilities; -1 = unassigned."""
    def is_assigned(self) -> bool: ...

class FacilityLocationProblem:
    """The problem and its solution. `facilities`, `consumers` and `distances` return copies: write facilities with
    set_assignment, and assign a whole matrix to `distances`. Every score and solve reads the inputs as they are
    then, and raises ValueError for two facilities or two consumers with one id.
    """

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
    """Consumer-to-facility meters (`distances[consumer][facility]`), such as road distances. Empty (the default) =
    `Location.distance_to`. Otherwise consumer_count x facility_count values in 0..2^53. Scoring, solving and
    `total_distance_meters()` raise ValueError for another shape or value, and when a distance x
    `distance_weight`, or a sum of them, could exceed 2^53.
    """
    @property
    def score(self) -> Score: ...
    def facility_count(self) -> int: ...
    def consumer_count(self) -> int: ...
    def total_cost(self) -> int:
        """Setup cost of the facilities in use."""
    def potential_cost(self) -> int:
        """Setup cost of every facility."""
    def total_distance_meters(self) -> int:
        """Total consumer-to-facility meters (from `distances` when given), without distance_weight."""
    def used_facility_count(self) -> int: ...
    def assignment(self) -> list[int]:
        """The current facility index per consumer (-1 = unassigned)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write every consumer's facility."""

def calculate_score(problem: FacilityLocationProblem) -> Score:
    """The score at the default constraints, also stored in problem.score."""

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
        """Ruin and recreate as an ordinary move, judged by the acceptance rule; one costs ~ruinCount * facility
        count evaluations. 0 = off.
        """
        ruin_recreate_max_ruin: int
        descent_weight: float
        """The probability that a step runs a best-improvement descent over nearby pairs (~2 * facility count
        evaluations per sweep) instead of one move. 0 = off.
        """

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        share: float
        """The share of the steps left by the built-in strategies that the custom moves below and the small moves
        divide equally (1 = all of them).
        """
        close_facility: bool
        """CloseFacilityMove: empty one used facility in a single step."""
        close_facility_keep: int
        """How many of a consumer's nearest facilities the custom moves look at when they close its facility. 0
        switches close_facility, swap_facility and resite_facility off.
        """
        close_facility_migrate_probability: float
        """The probability that the consumers of an emptied facility go together to one other site instead of being
        spread over the open ones.
        """
        swap_facility: bool
        """SwapFacilityMove: open a closed facility and close the one that serves its surroundings in a single
        step. Without it the search keeps the facilities it first settles on.
        """
        open_facility: bool
        """OpenFacilityMove (off by default): open a closed facility and let it take the consumers nearer to it
        while it has room. No facility closes, so it reaches a solution with one facility more. resite_facility
        does that too.
        """
        resite_facility: bool
        """ResiteFacilitiesMove: open and close up to two facilities each around one consumer, then let consumers
        move and trade places while the distance falls.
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

        nearby_probability: float
        """The probability that a swap partner (and the LNS related ruin) is drawn among nearby consumers instead
        of among all. 0 = off.
        """
        nearby_size: int
        value_recommender_probability: float
        """The probability that a change move draws the new facility from the consumer's value_recommender_keep
        nearest instead of from all.
        """
        value_recommender_keep: int

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = auto: clamp(8 * consumer count, 400, 3200), ending on a descent over the last tenth of the limit (a
        length you set does not). A stalled search restarts with twice the length while the next stage fits in
        the budget, unless the solve starts from a given solution.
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
    """Construction, then late acceptance with ruin and recreate and the facility moves. Solves in place: sets
    consumer.facility and problem.score.
    """

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, problem: FacilityLocationProblem) -> None: ...
    def solve_with_constraints(self, problem: FacilityLocationProblem, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see `optimaru.facility_location.constraints`), None =
        the defaults.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(
    problem: FacilityLocationProblem, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}.

    "costs" has one entry per facility.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.facility_location.constraints.score()` turns
    it into a score.
    """

def recommend_placements(
    problem: FacilityLocationProblem, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a consumer id, best first: "value" (a facility id), "score", "score_change" and
    "constraints". Read-only.
    """

def explain_placements(problem: FacilityLocationProblem, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
