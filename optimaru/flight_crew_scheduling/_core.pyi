"""Type stubs of the flight-crew-scheduling C++ solver.

Airports, employees and flights are referenced by list index. Times are minutes from a reference epoch (the Unix
epoch in the models); days are ``floor(minutes / 1440)``.
"""

from collections.abc import Callable, Iterable
from typing import Any

from .. import _settings
from .._settings import ConstraintInfo as ConstraintInfo

class Score:
    """Two-level score, compared hard first; higher is better. `hard` 0 is feasible, `soft` is the objective."""
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Airport:
    """An airport."""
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
    """A crew member."""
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
    """Index into the airports."""
    skills: list[str]
    unavailable_days: set[int]
    """Day indices, ``floor(minutes / 1440)``."""

class Flight:
    """A flight. Times are minutes from the reference epoch (UTC)."""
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
    """One crew seat of a flight. `employee` is the decision."""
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
    """Index into the employees; -1 = unassigned."""
    pinned: bool
    """True keeps the employee; the seat still counts in the score."""

class FlightCrewSchedule:
    """The problem and its solution. Element access of `flight_assignments` returns copies; write employees with
    set_assignment. Scoring and solving raise ValueError for two employees or two flight assignments with one
    id.
    """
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
        """The current employee per seat (-1 = unassigned)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write every seat's employee."""

def calculate_score(schedule: FlightCrewSchedule) -> Score:
    """The score at the default constraints, also stored in schedule.score."""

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
        acceptance: dict[str, object] | None = None,
        ruin_recreate: dict[str, object] | None = None,
        run: dict[str, object] | None = None,
    ) -> None: ...
    GROUPS: tuple[str, ...]
    def to_dict(self) -> dict[str, dict[str, object]]:
        """Every setting by group and name: the shape of a request's ``solver_parameters``."""
        ...

    class Construction(_settings.Construction):
        """``config.construction``: The first solution s0."""

    construction: Construction
    """The first solution s0."""

    class Stop(_settings.Stop):
        """``config.stop``: When the search stops: the first limit reached."""

        target_score: tuple[int, float]
        """Stop early at or above this score. (0, -inf) stops at the first feasible."""

    stop: Stop
    """When the search stops: the first limit reached."""

    class Perturbation(_settings.Perturbation):
        """``config.perturbation``: When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    perturbation: Perturbation
    """When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    class CustomMoves(_settings.CustomMoves):
        """``config.custom_moves``: A step's move: your own moves in C++ (`optimaru.moves`), by their share of all steps."""

        # Written by scripts/catalog.py from cpp/*/move/custom/:
        # End of scripts/catalog.py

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
        """0 = automatic: clamp(4 * seats, 400, 3200). The automatic length ends on a descent over the last tenth
        of the limit; one you set does not.
        """

    acceptance: Acceptance
    """Whether the candidate becomes the current solution."""

    class RuinRecreate(_settings.RuinRecreate):
        """``config.ruin_recreate``: The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

    ruin_recreate: RuinRecreate
    """The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

    class Run(_settings.Run):
        """``config.run``: Seeds, parallel starts and debugging aids."""

        on_new_best: Callable[[int, Score], None] | None
        """Called with (step, score) on every new best solution."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: FlightCrewSchedule) -> None:
        """Solves in place: sets the seats' employees and schedule.score. Pinned seats keep their employee."""

    def solve_with_constraints(self, schedule: FlightCrewSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see `optimaru.flight_crew_scheduling.constraints`);
        None = the default set. A name may be picked several times, each pick with its own knobs, and the picks
        add up.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(
    schedule: FlightCrewSchedule, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}.

    "costs" has one entry per employee, one without flights included.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.flight_crew_scheduling.constraints.score()`
    turns it into a score.
    """

def recommend_placements(
    schedule: FlightCrewSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a flight assignment id, best first: "value" (an employee id), "score",
    "score_change" and "constraints". Read-only.
    """

def explain_placements(schedule: FlightCrewSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """For each placed one, the score at its best other value ("alternative"), by constraint. For each unplaced
    one, its best place and "blocked_by". Read-only.
    """

def constraint_info() -> list[ConstraintInfo]:
    """The constraint catalog, in list_constraints() order. The last row, disruption_cost, is in no default set: it
    needs a reference plan.
    """
