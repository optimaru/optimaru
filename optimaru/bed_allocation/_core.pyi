"""Type stubs of the bed-allocation C++ solver.

The plan object holds the solution: each stay's `bed`, a bed index, -1 = unassigned or `no_bed_value()` = left
without a bed. The engine's own score has no medium level: ``engine.soft = medium * 10**9 + soft``, which keeps
the order of the levels while |soft| < 10**9.
"""

from collections.abc import Callable, Iterable, Sequence
from enum import Enum
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """Hard, medium and soft level, compared in that order. hard 0 = feasible."""
    @property
    def hard(self) -> int: ...
    @property
    def medium(self) -> int: ...
    @property
    def soft(self) -> int: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Gender(Enum):
    MALE = ...
    FEMALE = ...

class GenderLimitation(Enum):
    ANY_GENDER = ...
    MALE_ONLY = ...
    FEMALE_ONLY = ...
    SAME_GENDER = ...

class Department:
    """A department. minimum_age / maximum_age: None = no limit."""
    def __init__(
        self,
        id: str,
        name: str,
        specialty_to_priority: dict[str, int] = ...,
        minimum_age: int | None = None,
        maximum_age: int | None = None,
    ) -> None: ...
    id: str
    name: str
    specialty_to_priority: dict[str, int]
    minimum_age: int | None
    maximum_age: int | None

class Room:
    """A room. `department` is an index into BedPlan.departments."""
    def __init__(
        self,
        id: str,
        name: str,
        department: int = 0,
        capacity: int = 1,
        gender_limitation: GenderLimitation = ...,
        equipment: list[str] = ...,
    ) -> None: ...
    id: str
    name: str
    department: int
    capacity: int
    gender_limitation: GenderLimitation
    equipment: list[str]

class Bed:
    """A bed. `room` is an index into BedPlan.rooms."""
    def __init__(self, id: str, room: int, index_in_room: int = 0) -> None: ...
    id: str
    room: int
    index_in_room: int

class Stay:
    """A patient stay. `bed` is the decision (see the module docstring). Dates are day numbers; night_count =
    departure - arrival + 1.
    """
    def __init__(
        self,
        id: str,
        patient_name: str,
        patient_gender: Gender,
        patient_age: int,
        arrival_day: int,
        departure_day: int,
        specialty: str = "",
        patient_preferred_maximum_room_capacity: int | None = None,
        patient_required_equipment: list[str] = ...,
        patient_preferred_equipment: list[str] = ...,
        bed: int = -1,
    ) -> None: ...
    id: str
    patient_name: str
    patient_gender: Gender
    patient_age: int
    patient_preferred_maximum_room_capacity: int | None
    patient_required_equipment: list[str]
    patient_preferred_equipment: list[str]
    arrival_day: int
    departure_day: int
    specialty: str
    bed: int
    def night_count(self) -> int: ...
    def same_night_count(self, other: Stay) -> int: ...

class BedPlan:
    """The problem and its solution. Element access of `stays` returns copies; write beds with set_assignment."""
    def __init__(
        self,
        departments: list[Department],
        rooms: list[Room],
        beds: list[Bed],
        stays: list[Stay],
    ) -> None: ...
    @property
    def departments(self) -> list[Department]: ...
    @property
    def rooms(self) -> list[Room]: ...
    @property
    def beds(self) -> list[Bed]: ...
    @property
    def stays(self) -> list[Stay]: ...
    @property
    def score(self) -> Score: ...
    def bed_count(self) -> int: ...
    def no_bed_value(self) -> int:
        """The value of a stay left without a bed: bed_count()."""
    def assignment(self) -> list[int]:
        """The current bed value per stay."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write every stay's bed value."""

def calculate_score(plan: BedPlan) -> Score:
    """The score at the default constraints, also stored in plan.score."""

class SolverConfig:
    """The solver settings, by stage of the solve. Read and write one as ``config.<group>.<name>``, or give whole
    groups when making it: ``SolverConfig(stop={"time_limit_seconds": 10})``. See `optimaru._config`.
    """

    def __init__(
        self,
        *,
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
    """When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own move, and your own in C++ (`libraries`)."""

        kempe_chain: bool
        """KempeChainMove: two beds trade the stays that share nights, so that neither is booked twice."""
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
        docs/move-libraries.md.
        """
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

    custom_moves: CustomMoves
    """A step's move: this use case's own move, and yours in C++ (`libraries`)."""

    class Moves:
        """``config.moves``: A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

        change_weight: float
        swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        nearby_probability: float
        """How often swap partners and the related ruin are drawn among stays with nearby dates. 0 turns nearby
        selection off.
        """
        nearby_size: int
        """Size of the nearby neighbor list."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(8 * stays, 8000, 12000). A stalled search restarts with twice the history while the
        next stage fits in the budget, unless the solve starts from a given solution. The automatic length ends
        on a descent over the last tenth of the limit; one you set does not.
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
        """Check every incremental score against a full recompute (debugging, much slower)."""
        on_new_best: Callable[[int, Score], None] | None
        """Called with (step, score) on every new best solution."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, plan: BedPlan) -> None:
        """Solves in place: sets stay.bed and plan.score. Every stay ends on a bed or on no_bed_value(), never on
        -1.
        """

    def solve_with_constraints(self, plan: BedPlan, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see optimaru.bed_allocation.constraints), None = the
        default set. The same constraint may be picked several times. plan.score and on_new_best report each
        constraint on the level its pick has.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order: the unit constraints, then the global mixed_gender_room_cost."""

def constraint_costs(plan: BedPlan, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "medium_fold": {"kind": "into_soft", "unit": 1e9}}}.

    "costs" has one entry per bed and a last one for "no bed", or one total for a global constraint. "units"
    lists the units a constraint evaluates: the beds, or [no_bed_value()] for unassigned_stays_cost.
    "medium_fold" is on every entry.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.bed_allocation.constraints.score()` turns it
    into a score.
    """

def recommend_placements(
    plan: BedPlan, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a stay id, best first: "value" (a bed id, None = no bed), "score", "score_change"
    and "constraints". Read-only.
    """

def explain_placements(plan: BedPlan, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
