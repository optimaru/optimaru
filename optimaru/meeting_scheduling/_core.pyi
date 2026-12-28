"""Type stubs of `optimaru.meeting_scheduling._core`, the meeting-scheduling C++ solver.

A meeting has one int variable for its starting time grain and its room together::

    grain_room = time_grain_pos * room_count + room_index   # -1 = unassigned

It occupies duration_in_grains consecutive grain indices from its start grain.

The constraints with their default weights; higher scores are better::

  hard    room_conflict_cost            -1 per overlapping grain of two meetings in one room
          overtime_cost                 -(last grain index) when no TimeGrain has that index
          required_attendance_conflict_cost  -1 per overlapping grain and person required in both
          room_capacity_cost            -1 per missing seat (required + preferred attendees)
          day_crossing_cost             -1 when the last grain is on another day than the first
  medium  required_and_preferred_attendance_conflict_cost  -1 per overlapping grain and person
                                        required in one meeting and preferred in the other
          preferred_attendance_conflict_cost  -1 per overlapping grain and person preferred in both
  soft    meeting_end_time_cost         -(last grain index) per meeting
          consecutive_meetings_cost     -100 per pair of meetings without a grain between them
          meeting_overlap_cost          -10 per overlapping grain of any two meetings
          larger_room_capacity_cost     -(capacity difference) per larger room
          room_change_cost              -1 per shared attendee of two meetings in different rooms, the later
                                        one starting at most 2 grains after the earlier one ends

The medium level is folded into the engine's soft score: ``soft = -(medium * MEDIUM_SCALE + raw soft)`` with
MEDIUM_SCALE = 1e6, so that medium outweighs soft.
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

MEDIUM_SCALE: float
GRAIN_LENGTH_IN_MINUTES: int

class Score:
    """The score. `hard` is the sum of violations (0 = feasible), `soft` the medium and soft levels together. Hard
    is compared first.
    """
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Person:
    """An attendee, referred to by position in the people list."""
    def __init__(self, id: str, full_name: str = "") -> None: ...
    id: str
    full_name: str

class TimeGrain:
    """A 15-minute time grain. `grain_index` (0 or more) is the unit of durations and overlaps; `day_of_year` and
    `starting_minute_of_day` place it on the calendar.
    """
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
    """A meeting room."""
    def __init__(self, id: str, name: str = "", capacity: int = 0) -> None: ...
    id: str
    name: str
    capacity: int

class Meeting:
    """A meeting. The attendees are positions in the people list, one per attendance."""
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
        """The number of required and preferred attendees."""

class MeetingAssignment:
    """The time and room of one meeting. `meeting` is a position in the meetings list; every meeting has exactly
    one assignment.
    """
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
    """time_grain_pos * room_count + room_index; -1 = unassigned."""
    pinned: bool
    """True: `grain_room` is scored but never changes."""

class MeetingSchedule:
    """The people, time grains, rooms, meetings and their assignments. A solve writes the assignments' `grain_room`
    and `score` in place.

    `meeting_assignments` and the other lists return copies: change the assignment with `set_assignment`. After
    a change of the meetings, grains or rooms, build a new MeetingSchedule: its tables are filled once, at the
    first score.
    """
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
        """time_grain_pos * room_count + room_index."""

    def time_grain_pos_of(self, grain_room: int) -> int: ...
    def room_index_of(self, grain_room: int) -> int: ...
    def assignment(self) -> list[int]:
        """The current grain_room per assignment."""

    def set_assignment(self, assignment: Sequence[int]) -> None:
        """Write every grain_room. The length must equal the number of assignments."""

def calculate_score(schedule: MeetingSchedule) -> Score:
    """Full recompute, also stored in `schedule.score`."""

def generate_demo_data() -> MeetingSchedule:
    """The demo instance: 20 people, 160 time grains, 3 rooms and 24 meetings, the same on every call."""

demo_data = generate_demo_data  # the former name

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
        """The probability per step of ruin and recreate as an ordinary move, judged by the acceptance (2e-4). 0 =
        off.
        """
        ruin_recreate_max_ruin: int
        """The most assignments one such move ruins (12)."""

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

        change_weight: float
        swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        day_fit_value_probability: float
        """The probability that a change move draws a start that keeps the meeting within one day. 0 = off."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = clamp(128 * assignment count, 3200, 6400), with a closing descent over the last tenth of the time
        limit; a length you set has none.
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
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: MeetingSchedule) -> None:
        """Solve in place: writes the assignments' grain_room and schedule.score. Pinned assignments keep their
        value.
        """

    def solve_with_constraints(self, schedule: MeetingSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by `constraints` (see `optimaru.meeting_scheduling.constraints`); None = the
        default set.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(schedule: MeetingSchedule, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "medium_fold": {"kind": "into_soft", "unit": 1e6}}}.

    "costs" has one value per (time grain, room) cell for the five per-meeting constraints, and one total for
    the seven that compare meetings ("global"). "medium_fold" is the same in every entry.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.meeting_scheduling.constraints.score()` turns
    it into a score.
    """

def recommend_placements(
    schedule: MeetingSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a meeting assignment id, best first: "value" (a (time grain id, room id) pair),
    "score", "score_change" and "constraints". Read-only.
    """

def explain_placements(schedule: MeetingSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
