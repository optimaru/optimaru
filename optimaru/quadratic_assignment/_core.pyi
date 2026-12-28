"""Type stubs of the quadratic-assignment C++ solver.

The problem object holds the solution: each facility's `location`, an index into `problem.locations` (-1 =
unassigned).
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, ClassVar, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Facility:
    def __init__(self, id: str, demand: int | None = None, location: int = -1) -> None: ...
    id: str
    demand: int | None
    """None = not listed (demand 0)."""
    location: int
    """The decision variable: index into problem.locations (-1 = unassigned)."""
    def is_assigned(self) -> bool: ...

class Location:
    """A site for one facility."""

    def __init__(self, id: str, capacity: int | None = None) -> None: ...
    id: str
    capacity: int | None
    """None = no limit."""

class FixedAssignment:
    """`location` must hold `facility` (both by index)."""

    def __init__(self, location: int, facility: int) -> None: ...
    location: int
    facility: int

class ForbiddenAssignment:
    """`facility` must not be at `location` (both by index). A repeated row counts once."""

    def __init__(self, facility: int, location: int) -> None: ...
    facility: int
    location: int

class QuadraticAssignmentProblem:
    """The problem and its solution. List attributes return copies: assign whole lists, and write locations with
    set_assignment. After a fact is assigned, the next score or solve checks the problem again; ids must be
    unique (ValueError).
    """

    def __init__(
        self,
        facilities: list[Facility],
        locations: list[Location],
        flows: list[list[int]],
        distances: list[list[int]],
        assignment_costs: list[list[int]] | None = None,
        fixed_assignments: list[FixedAssignment] = ...,
        forbidden_assignments: list[ForbiddenAssignment] = ...,
        warm_start: bool = False,
    ) -> None: ...
    facilities: list[Facility]
    locations: list[Location]
    flows: list[list[int]]
    """n x n, by facility."""
    distances: list[list[int]]
    """n x n, by location."""
    assignment_costs: list[list[int]] | None
    """n x n, facility by location; None = no direct cost."""
    fixed_assignments: list[FixedAssignment]
    forbidden_assignments: list[ForbiddenAssignment]
    warm_start: bool
    """Start the next solve from the current assignment, which must fill every location (else ValueError). Every
    solve resets it to False.
    """
    @property
    def score(self) -> Score | None:
        """A copy of the last computed score, None before the first one. Later writes do not reset it."""
    def size(self) -> int: ...
    def facility_count(self) -> int: ...
    def location_count(self) -> int: ...
    def is_bijection(self) -> bool:
        """Every facility has a location of its own."""
    def flow_distance_cost(self) -> int:
        """Sum over assigned facilities a, b of `flows[a][b] * distances[loc a][loc b]`."""
    def assignment_cost(self) -> int:
        """Sum over assigned facilities f of `assignment_costs[f][loc f]` (0 without a matrix)."""
    def total_cost(self) -> int:
        """Flow-distance plus direct cost, unweighted."""
    def assignment(self) -> list[int]:
        """Per location, the index of its facility (-1 = empty)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write the whole assignment, per location (-1 = empty). Facilities not named become unassigned. Raises
        ValueError for a facility named twice or an index out of range.
        """

def calculate_score(problem: QuadraticAssignmentProblem) -> Score:
    """The score at the default constraints, also stored in problem.score."""

class AcceptorType:
    HILL_CLIMBING: ClassVar[AcceptorType]
    LATE_ACCEPTANCE: ClassVar[AcceptorType]
    ENTITY_TABU: ClassVar[AcceptorType]
    SIMULATED_ANNEALING: ClassVar[AcceptorType]
    GREAT_DELUGE: ClassVar[AcceptorType]
    STEP_COUNTING_HILL_CLIMBING: ClassVar[AcceptorType]
    RECORD_TO_RECORD_TRAVEL: ClassVar[AcceptorType]
    @property
    def name(self) -> str: ...
    @property
    def value(self) -> int: ...

class SolverConfig:
    """The solver settings, by stage of the solve. Read and write one as ``config.<group>.<name>``, or give whole
    groups when making it: ``SolverConfig(stop={"time_limit_seconds": 10})``. See `optimaru._config`.
    """

    def __init__(
        self,
        *,
        stop: dict[str, object] | None = None,
        custom_moves: dict[str, object] | None = None,
        acceptance: dict[str, object] | None = None,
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
        """Wall-clock budget (30 s). 0 returns the start unchanged."""
        unimproved_time_limit_seconds: float
        step_limit: int
        """0 = no step limit."""
        unimproved_step_limit: int
        target_score: tuple[int, float]
        """(hard, soft): stop once the best score reaches this. (0, -inf) stops at the first feasible solution."""

    stop: Stop
    """When the search stops: the first limit reached."""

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

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        rule: AcceptorType
        """LATE_ACCEPTANCE by default."""
        late_acceptance_size: int
        """0 = auto: clamp(8 * facility count, 400, 3200), ending on a descent over the last tenth of the limit (a
        length you set does not). A stalled search restarts with twice the length while the next stage fits in
        the budget, unless the solve starts from a given solution.
        """
        entity_tabu_size: int
        """For how many steps a moved facility stays tabu (7; >= 0). Only non-worsening swaps are accepted, so it
        climbs like HILL_CLIMBING.
        """
        simulated_annealing_starting_temperature: tuple[int, float]
        """The (hard, soft) starting temperature, cooling to 0 over the solve. (0, 0) (default) = auto: hard 0,
        soft = simulated_annealing_temperature_fraction x |start soft| (at least 1).
        """
        simulated_annealing_temperature_fraction: float
        """The auto temperature as a fraction of the start's |soft| (0.01; > 0)."""
        great_deluge_water_level_step: tuple[int, float]
        """How much the (hard, soft) water level rises per step, from the start's score. (0, 0) (default) keeps it
        there: only moves at or above the start's score are taken.
        """
        step_counting_hill_climbing_size: int
        """The bar is reset to the current score every this many steps (400; > 0)."""
        record_to_record_start_gap: float
        """The gap below the best score still accepted at the start of the solve, as a fraction of the start's
        |soft| (0.02; >= 0).
        """
        record_to_record_end_gap: float
        """RECORD_TO_RECORD_TRAVEL: the gap at the end of the solve (0.0 by default; >= 0)."""

    acceptance: Acceptance
    """Whether the candidate becomes the current solution."""

    class Run:
        """``config.run``: Seeds, parallel starts and debugging aids."""

        random_seed: int
        parallel_solver_count: int
        """Independent starts (seed + i each); the best wins."""
        full_assert: bool
        on_new_best: Callable[[int, Score], None] | None

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Swap moves from the identity or the warm start, late acceptance by default. Solves in place: sets
    facility.location and problem.score, and resets warm_start to False.
    """

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, problem: QuadraticAssignmentProblem) -> None: ...
    def solve_with_constraints(
        self, problem: QuadraticAssignmentProblem, constraints: Iterable[Any] | None = ...
    ) -> None:
        """The same solve, scored by the constraints given (see optimaru.quadratic_assignment.constraints), None =
        the defaults. There is no medium level: level="medium" raises ValueError.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(
    problem: QuadraticAssignmentProblem, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str, "default_weight":
    float, "default_level": str, optionally "units": [int, ...] and "signed": True}}.

    "costs" has one entry per location, or one total for assignment_cost and flow_distance_cost. "units": the
    locations a side constraint evaluates, ascending; only these pay a literal offset. "signed": the objective's
    data holds a negative entry, so it cannot be hard.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.quadratic_assignment.constraints.score()`
    turns it into a score.
    """

def recommend_placements(
    problem: QuadraticAssignmentProblem, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a facility id, best first: "value" (a location id), "score", "score_change" and
    "constraints". Read-only.
    """

def explain_placements(problem: QuadraticAssignmentProblem, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
