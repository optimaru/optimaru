"""Type stubs for `optimaru.bed_allocation._core` — the bed-allocation C++ solver.

The compiled module wraps the C++ domain in `optimaru/bed_allocation/cpp`,
which imports the generic engine in `core/optimaru`.

The only decision variable is `Stay.bed` (assignment-shape int)::

    -1                            uninitialized (no score contribution)
    0..bed_count()-1              real bed index
    bed_count() == no_bed_value() "no bed" sentinel — the stay is left
                                  unassigned; penalized per night at the
                                  medium level

Score convention (hard / medium / soft levels; all penalties),
at the default weights (the C++ components' kDefaultWeight, see constraint_info()):
  hard 1.  bed_conflict_cost                  overlapping nights in one bed x -1000
  hard 2.  female_in_male_room_cost           female in a MALE_ONLY room, nights x -50
  hard 3.  male_in_female_room_cost           male in a FEMALE_ONLY room, nights x -50
  hard 4.  mixed_gender_room_cost             mixed overlapping nights in a SAME_GENDER
                                              room x -1000 (global)
  hard 5.  department_min_age_cost            below department minimum age, nights x -100
  hard 6.  department_max_age_cost            above department maximum age, nights x -100
  hard 7.  required_patient_equipment_cost    room short of required equipment: nights x
                                              (required equipment the room HAS) x -50
                                              (so a room with none costs 0)
  medium 8. unassigned_stays_cost             nights of "no bed" stays x -1 (medium units)
  soft 9.  preferred_max_room_capacity_cost   room above preferred capacity, nights x -8
  soft 10. department_specialty_cost          specialty not offered by the department,
                                              nights x -10
  soft 11. department_specialty_priority_cost priority p > 1: nights x (p-1) x -10
  soft 12. preferred_patient_equipment_cost   nights x (missing preferred equipment) x -50

Internally the engine uses Score(int64 hard, double soft), mapped as
`engine.soft = medium * 10**9 + soft` (the domain's medium fold, "into_soft" with
unit 10**9; level priority holds while |soft| < 10**9; see
cpp/ba/model/domain.hpp for the exact rules). Medium weights are in medium units:
unassigned_stays_cost's default weight is 1, not 10**9.
"""

from collections.abc import Callable, Iterable, Sequence
from enum import Enum
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """Hard / medium / soft score. hard 0 == feasible. Lexicographic comparison (hard first)."""
    @property
    def hard(self) -> int: ...
    @property
    def medium(self) -> int: ...
    @property
    def soft(self) -> int: ...
    def is_feasible(self) -> bool:
        """True when hard >= 0: no hard constraint is violated."""

class Gender(Enum):
    MALE = ...
    FEMALE = ...

class GenderLimitation(Enum):
    ANY_GENDER = ...
    MALE_ONLY = ...
    FEMALE_ONLY = ...
    SAME_GENDER = ...

class Department:
    """Problem fact: a department. minimum_age/maximum_age None == no limit."""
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
    """Problem fact: a room. `department` is an index into BedPlan.departments."""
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
    """Problem fact (the value a stay is assigned): a bed. `room` is an index into BedPlan.rooms."""
    def __init__(self, id: str, room: int, index_in_room: int = 0) -> None: ...
    id: str
    room: int
    index_in_room: int

class Stay:
    """One patient stay. `bed` is the decision variable
    (see the encoding in the module docstring), written by the solver. Dates are integer
    day indices (only differences matter; night_count = departure - arrival + 1)."""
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
    """The whole problem and its solution. solve changes the stays' `bed` and `score` in
    place.

    Note: list attributes such as `stays` return copies, so use `set_assignment`
    to change assignments."""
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
        """The "no bed" sentinel value (== bed_count())."""
    def assignment(self) -> list[int]:
        """Current bed value per stay (the solution)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Bulk-write the decision variable (`stays` returns copies, so writing
        individual elements has no effect)."""

def calculate_score(plan: BedPlan) -> Score:
    """Full recompute of the hard / medium / soft score (also stored in plan.score)."""

class SolverConfig:
    """The solver settings, by stage of the solve: ``stop``, ``perturbation``, ``custom_moves``, ``moves``, ``selection``, ``acceptance``, ``ruin_recreate``, ``run``.

    Read and write a setting as ``config.<group>.<name>``, or give whole groups when making it:
    ``SolverConfig(stop={"time_limit_seconds": 10})``. See `optimaru._config`."""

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
        target_score: tuple[int, int, int]
        """Stop early once (hard, medium, soft) is reached. -(2**63) on medium or
        soft means no floor on the soft side (only hard is compared), so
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

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own move, and your own in C++ (`libraries`)."""

        kempe_chain: bool
        """Enable KempeChainMove: two beds trade the stays that share nights, so that neither is
        booked twice."""
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++: what `optimaru.moves.build` and `optimaru.moves.load`
        return. None by default. See docs/move-libraries.md."""
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1); the
        other moves share the rest as they would without a library."""

    custom_moves: CustomMoves
    """A step's move: this use case's own move, and your own in C++ (`libraries`)."""

    class Moves:
        """``config.moves``: A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

        change_weight: float
        swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        nearby_probability: float
        """Biases swap partners / related ruin toward stays with nearby date ranges.
        0 disables nearby selection."""
        nearby_size: int
        """Size of the nearby neighbor list."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(8 * stays, 8000, 12000). The first stage's length: the search restarts with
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
        """Full score checks: compares the incremental score to a full recompute after every move
        (for debugging; very slow)."""
        on_new_best: Callable[[int, Score], None] | None
        """Called with (step, score) on every new best solution."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, plan: BedPlan) -> None:
        """Solves in place: fills stays[*].bed and plan.score. Every stay ends
        with a real bed or the "no bed" sentinel value (never -1)."""

    def solve_with_constraints(self, plan: BedPlan, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.bed_allocation.constraints). The given list replaces the default set; None
        keeps the default set. A name may be picked several times: each pick is its own
        instance with its own knobs, its level included, and the instances add up.
        plan.score reports the three levels the assembly put the terms on
        (unassigned_stays_cost with level="soft" lands on soft, a soft constraint with
        level="medium" on medium), and so does every score passed to on_new_best."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case:
    the unit constraints, then the global mixed_gender_room_cost).
    The same names optimaru.bed_allocation.constraints uses."""

def constraint_costs(plan: BedPlan, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw per-unit cost of every constraint, before weight/exponent/offset/level:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str,
    "medium_fold": {"kind": "into_soft", "unit": 1e9}}}. Units are the assignable values
    (beds in order, then the "no bed" sentinel); a global constraint has one entry. A unit
    constraint's "units" lists the units it evaluates, where a literal offset (clip=False)
    charges a raw 0: the real beds for the per-bed constraints (never the sentinel),
    [no_bed_value()] for unassigned_stays_cost. None = the default
    constraints; a pick list (as for solve) scores exactly those picks, each entry
    carrying its pick's knobs, the k-th pick of a name keyed "<name>#<k>" from the second
    on. `medium_fold` is on EVERY entry (the fold belongs to the domain), and
    `optimaru.bed_allocation.constraints.score()` applies it."""

def recommend_placements(
    plan: BedPlan, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a stay id, best first (optimaru._placements): "value" (a bed id, or
    None for no bed), "score", "score_change" and "constraints". Read-only."""

def explain_placements(plan: BedPlan, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
    """The constraint catalog, in list_constraints() order: each component's default
    level and weight (in units of that level; unassigned_stays_cost is medium, weight 1),
    whether its level may be flipped, whether it is a reward, and whether it is scored
    when no constraints are given.

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
