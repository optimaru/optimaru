"""Type stubs for `optimaru.flight_crew_scheduling._core` — the flight-crew-scheduling C++ solver.

The compiled module wraps the C++ domain in `optimaru/flight_crew_scheduling/cpp`,
which imports the generic engine in `core/optimaru`.

Domain: a assignment-shaped problem picking a crew member (employee index) for every crew
seat of a flight (FlightAssignment). Airport/employee/flight references are all list
indices (the pydantic mirror `optimaru.flight_crew_scheduling.models` uses code/id string references).

Time unit: minutes from a reference epoch (Unix in the model). Dates are day indices
obtained as floor(minutes / 1440).

Score convention: hard/soft, at the default weights — the C++ components'
defaults (constraint_info()):
  hard 1. required_skill_cost                -100 per assignment without the skill
  hard 2. flight_conflict_cost               -10 per overlapping assignment pair of one crew member
  hard 3. transfer_between_two_flights_cost  -1 per disconnected consecutive assignment pair
  hard 4. employee_unavailability_cost       -10 per assignment on an unavailable day
  soft 5. first_assignment_not_departing_from_home_cost  -1000
  soft 6. last_assignment_not_arriving_at_home_cost      -1000
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """Two-level score (hard, soft). `hard` is the weighted violation sum (0 == feasible); `soft` is
    the objective. Lexicographic comparison (hard first). Less negative is better."""
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when hard >= 0: no hard constraint is violated."""

class Airport:
    """Problem fact: an airport. Other objects reference it by index into this list."""
    def __init__(
        self,
        code: str,
        name: str = "",
        latitude: float = 0.0,
        longitude: float = 0.0,
    ) -> None: ...
    code: str
    name: str
    latitude: float
    longitude: float

class Employee:
    """Problem fact (value range): a crew member."""
    def __init__(
        self,
        id: str,
        name: str = "",
        home_airport: int = -1,
        skills: list[str] = ...,
        unavailable_days: set[int] = ...,
    ) -> None: ...
    id: str
    name: str
    home_airport: int
    """Index into the airports list."""
    skills: list[str]
    unavailable_days: set[int]
    """Set of day indices of unavailable days (floor(minutes / 1440))."""

class Flight:
    """Problem fact: a flight. Times are minutes from the reference epoch (UTC)."""
    def __init__(
        self,
        flight_number: str,
        departure_airport: int,
        departure_utc: int,
        arrival_airport: int,
        arrival_utc: int,
    ) -> None: ...
    flight_number: str
    departure_airport: int
    departure_utc: int
    arrival_airport: int
    arrival_utc: int

class FlightAssignment:
    """One crew seat of a flight. `employee` is the decision
    variable (-1 == unassigned), written by the solver."""
    def __init__(
        self,
        id: str,
        flight: int,
        index_in_flight: int = 0,
        required_skill: str = "",
        employee: int = -1,
        pinned: bool = False,
    ) -> None: ...
    id: str
    flight: int
    index_in_flight: int
    required_skill: str
    employee: int
    """Index into the employees list; -1 == unassigned."""
    pinned: bool
    """If True, employee is fixed (it counts in the score but never moves)."""

class FlightCrewSchedule:
    """Problem and solution in one object. solve changes the flight_assignments' `employee` and
    `score` in place.
    Every employee and every flight assignment needs an id of its own: scoring and solving
    raise ValueError for two employees or two flight assignments with one id.

    Note: list attributes such as `flight_assignments` return copies, so use
    `set_assignment` to change assignments."""
    def __init__(
        self,
        airports: list[Airport],
        employees: list[Employee],
        flights: list[Flight],
        flight_assignments: list[FlightAssignment],
    ) -> None: ...
    airports: list[Airport]
    employees: list[Employee]
    flights: list[Flight]
    flight_assignments: list[FlightAssignment]
    @property
    def score(self) -> Score: ...
    @property
    def prepared(self) -> bool: ...
    def assignment(self) -> list[int]:
        """Current employee index per seat (-1 == unassigned)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Bulk-write the decision variable (length == number of seats)."""

def calculate_score(schedule: FlightCrewSchedule) -> Score:
    """Full recalculation (also stored in schedule.score)."""

class SolverConfig:
    """The solver settings, by stage of the solve: ``stop``, ``perturbation``, ``custom_moves``, ``moves``, ``acceptance``, ``ruin_recreate``, ``run``.

    Read and write a setting as ``config.<group>.<name>``, or give whole groups when making it:
    ``SolverConfig(stop={"time_limit_seconds": 10})``. See `optimaru._config`."""

    def __init__(
        self,
        *,
        stop: dict[str, object] | None = None,
        perturbation: dict[str, object] | None = None,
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
        """Stop early at or above this score. (0, -inf) stops at the first feasible."""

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

        change_weight: float
        swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(4 * seats, 400, 3200).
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
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: FlightCrewSchedule) -> None:
        """Solves in place: fills the employee assignments and score. Pinned
        seats are kept."""

    def solve_with_constraints(self, schedule: FlightCrewSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.flight_crew_scheduling.constraints). The given list replaces the default set; None
        keeps the default set. A name may be picked several times: each pick is its own
        instance with its own knobs, and the instances add up."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case):
    required_skill_cost, flight_conflict_cost, transfer_between_two_flights_cost,
    employee_unavailability_cost, first_assignment_not_departing_from_home_cost,
    last_assignment_not_arriving_at_home_cost. The same names optimaru.flight_crew_scheduling.constraints uses."""

def constraint_costs(
    schedule: FlightCrewSchedule, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw per-employee cost of every constraint, before weight/exponent/offset/level:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}, one cost per employee (every
    employee is evaluated, an idle one included). None = the default constraints; a
    pick list (as for solve) scores exactly those picks, each entry carrying its pick's
    knobs, the k-th pick of a name keyed "<name>#<k>" from the second on.
    optimaru.flight_crew_scheduling.constraints.score() turns it into a score."""

def recommend_placements(
    schedule: FlightCrewSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a flight assignment id, best first (optimaru._placements): "value" (an
    employee id), "score", "score_change" and "constraints". Read-only."""

def explain_placements(schedule: FlightCrewSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
    required_skill_cost (hard, 100), flight_conflict_cost (hard, 10),
    transfer_between_two_flights_cost (hard, 1), employee_unavailability_cost (hard, 10),
    first_assignment_not_departing_from_home_cost (soft, 1000),
    last_assignment_not_arriving_at_home_cost (soft, 1000); all flippable, none a reward,
    all scored by default (default_enabled).

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
