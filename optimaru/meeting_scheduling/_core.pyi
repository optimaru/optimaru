"""Type stubs for `optimaru.meeting_scheduling._core` — the meeting-scheduling C++ solver.

The compiled module wraps the C++ domain in `optimaru/meeting_scheduling/cpp`,
which imports the generic engine in `core/optimaru`.

Constraints (hard / medium / soft levels) and the score mapping
(registry names; default weights per raw unit):
  hard 1. room_conflict_cost        -1 per overlapping grain of two meetings in one room
  hard 2. overtime_cost             -lastTimeGrainIndex when no TimeGrain exists at the
                                    last grain index
  hard 3. required_attendance_conflict_cost  -1 per overlapping grain of pairs sharing a
                                    required attendee
  hard 4. room_capacity_cost        -(shortfall) when needed seats (required+preferred)
                                    exceed the room capacity
  hard 5. day_crossing_cost         -1 when start and end days differ
  med  6. required_and_preferred_attendance_conflict_cost  -1 medium per overlapping
                                    grain of (required, preferred) pairs
  med  7. preferred_attendance_conflict_cost  -1 medium per overlap of pairs sharing a
                                    preferred attendee
  soft 8. meeting_end_time_cost     -lastTimeGrainIndex (per meeting)
  soft 9. consecutive_meetings_cost  -100 per adjacent meeting pair
  soft 10. meeting_overlap_cost     -10 per overlapping grain of distinct meetings
  soft 11. larger_room_capacity_cost  -(capacity difference) per larger room
  soft 12. room_change_cost         -1 when an attendee's consecutive (gap <= 2 grains)
                                    meetings change room

The engine score is Score(hard int, soft float), so medium is folded into
soft: ``soft = -(medium penalty * MEDIUM_SCALE + raw soft penalty)``
(MEDIUM_SCALE == 1e6; medium always dominates soft).

A meeting's starting time grain and room are one decision
variable, the composite encoding ``grain_room = time_grain_pos * room_count + room_index``
(-1 == unassigned). A meeting occupies duration_in_grains consecutive grain indices
from its start grain, and every overlap constraint is computed over that whole span.
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

MEDIUM_SCALE: float
GRAIN_LENGTH_IN_MINUTES: int

class Score:
    """Two-level score (hard, soft). `hard` is the integer violation sum (0 == feasible); `soft`
    is the folded medium/soft objective. Lexicographic comparison (hard first)."""
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when hard >= 0: no hard constraint is violated."""

class Person:
    """An attendee (fixed input). Referenced by index into the people list."""
    def __init__(self, id: str, full_name: str = "") -> None: ...
    id: str
    full_name: str

class TimeGrain:
    """A 15-minute time grain (fixed input). grain_index (0 or more) is the unit of duration/overlap,
    and (day_of_year, starting_minute_of_day) is the calendar position."""
    def __init__(
        self,
        id: str,
        grain_index: int,
        day_of_year: int,
        starting_minute_of_day: int,
    ) -> None: ...
    id: str
    grain_index: int
    day_of_year: int
    starting_minute_of_day: int

class Room:
    """A meeting room, fixed input (capacity is used by room_capacity_cost / larger_room_capacity_cost)."""
    def __init__(self, id: str, name: str = "", capacity: int = 0) -> None: ...
    id: str
    name: str
    capacity: int

class Meeting:
    """A meeting (fixed input). required/preferred_attendees are lists of people
    indices — one element is one attendance."""
    def __init__(
        self,
        id: str,
        topic: str = "",
        duration_in_grains: int = 1,
        required_attendees: Sequence[int] = (),
        preferred_attendees: Sequence[int] = (),
        entire_group_meeting: bool = False,
    ) -> None: ...
    id: str
    topic: str
    duration_in_grains: int
    required_attendees: list[int]
    preferred_attendees: list[int]
    entire_group_meeting: bool
    def required_capacity(self) -> int:
        """Required + preferred attendee count."""

class MeetingAssignment:
    """The (start grain, room) assignment of one meeting. `grain_room` is
    the composite decision variable (-1 == unassigned); meeting is a meetings index, and
    meetings and assignments must be 1:1."""
    def __init__(
        self,
        id: str,
        meeting: int,
        grain_room: int = -1,
        pinned: bool = False,
    ) -> None: ...
    id: str
    meeting: int
    grain_room: int
    """time_grain_pos * room_count + room_index; -1 == unassigned."""
    pinned: bool
    """If True, grain_room is fixed (it counts in the score but never moves)."""

class MeetingSchedule:
    """The schedule: people + time_grains/rooms (value ranges) + meetings +
    meeting_assignments (entities). solve changes the assignments' `grain_room` and
    `score` in place.

    Note: list attributes such as `meeting_assignments` return copies, so use
    `set_assignment` to change assignments. After changing the structure
    (meetings/grains/rooms), build a new MeetingSchedule (derived tables are
    prepared once, at the first scoring)."""
    def __init__(
        self,
        people: Sequence[Person],
        time_grains: Sequence[TimeGrain],
        rooms: Sequence[Room],
        meetings: Sequence[Meeting],
        meeting_assignments: Sequence[MeetingAssignment],
    ) -> None: ...
    people: list[Person]
    time_grains: list[TimeGrain]
    rooms: list[Room]
    meetings: list[Meeting]
    meeting_assignments: list[MeetingAssignment]
    @property
    def score(self) -> Score: ...
    @property
    def prepared(self) -> bool: ...
    def time_grain_count(self) -> int: ...
    def room_count(self) -> int: ...
    def grain_room_count(self) -> int: ...
    def grain_room_of(self, time_grain_pos: int, room_index: int) -> int:
        """Composite value encoding: time_grain_pos * room_count + room_index."""

    def time_grain_pos_of(self, grain_room: int) -> int: ...
    def room_index_of(self, grain_room: int) -> int: ...
    def assignment(self) -> list[int]:
        """Current grain_room per assignment (-1 == unassigned)."""

    def set_assignment(self, assignment: Sequence[int]) -> None:
        """Bulk-write every grain_room (length must equal the number of assignments)."""

def calculate_score(schedule: MeetingSchedule) -> Score:
    """Full recalculation (also stored in schedule.score)."""

def generate_demo_data() -> MeetingSchedule:
    """The demo instance (deterministic): 20 people, 160 time grains, 3 rooms, 24 meetings."""

demo_data = generate_demo_data  # the name before 0.5.1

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
        """Stop early once bestScore >= (hard, soft); (0, -inf) stops at the first
        feasible."""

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
        """Per-step probability of also drawing destroy-repair as an ordinary move judged by
        the acceptor (0 disables; default 2e-4, tuned by the quality bench)."""
        ruin_recreate_max_ruin: int
        """Upper bound on assignments ruined by one as-move destroy-repair (default 12)."""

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

        change_weight: float
        swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        day_fit_value_probability: float
        """Probability that a change move draws only start grains that keep the meeting
        within one day (0 disables)."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(128 * assignments, 3200, 6400).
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
    def solve(self, schedule: MeetingSchedule) -> None:
        """Solves in place: writes the assignments' grain_room and schedule.score.
        Pinned assignments are kept."""

    def solve_with_constraints(self, schedule: MeetingSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.meeting_scheduling.constraints). The given list replaces the default set; None
        keeps the default set. A name may be picked several times: each pick is its own
        instance with its own knobs, and the instances add up."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case:
    the five per-meeting constraints, then the seven pair constraints).
    The same names optimaru.meeting_scheduling.constraints uses."""

def constraint_costs(schedule: MeetingSchedule, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Per-constraint, per-unit **raw** costs — before weight/exponent/offset/level rounding.
    A unit is a (time grain, room) cell; a pair (global) constraint reports one cost.
    `optimaru.meeting_scheduling.constraints.score()` takes these and produces a score:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str,
    "medium_fold": {"kind": "into_soft", "unit": 1e6}}}. The medium fold belongs
    to the domain, so EVERY entry carries it. None = the default constraints; a pick
    list (as for solve) scores exactly those picks, each entry carrying its pick's
    knobs, the k-th pick of a name keyed "<name>#<k>" from the second on."""

def recommend_placements(
    schedule: MeetingSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a meeting assignment id, best first (optimaru._placements): "value" (a
    (time grain id, room id) pair), "score", "score_change" and "constraints". Read-only."""

def explain_placements(schedule: MeetingSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
    """The constraint catalog, in list_constraints() order: the default level and
    weight of each constraint (required_and_preferred_attendance_conflict_cost and
    preferred_attendance_conflict_cost are medium at weight 1 in medium units;
    consecutive_meetings_cost soft at 100, meeting_overlap_cost soft at 10; every
    other constraint at weight 1). All flippable, none a reward, all enabled by
    default.

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
