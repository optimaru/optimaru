"""Type stubs for the compiled `optimaru.conference_scheduling._core` extension."""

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

class Timeslot:
    id: str
    start_minute: int
    end_minute: int
    talk_types: list[int]
    tags: list[str]
    def __init__(
        self,
        id: str,
        start_minute: int,
        end_minute: int,
        talk_types: list[int],
        tags: list[str] = ...,
    ) -> None: ...
    def duration_in_minutes(self) -> int: ...

class Room:
    id: str
    name: str
    capacity: int
    talk_types: list[int]
    unavailable_timeslots: list[int]
    tags: list[str]
    def __init__(
        self,
        id: str,
        name: str = ...,
        capacity: int = ...,
        talk_types: list[int] = ...,
        unavailable_timeslots: list[int] = ...,
        tags: list[str] = ...,
    ) -> None: ...

class Speaker:
    id: str
    name: str
    unavailable_timeslots: list[int]
    required_timeslot_tags: list[str]
    preferred_timeslot_tags: list[str]
    prohibited_timeslot_tags: list[str]
    undesired_timeslot_tags: list[str]
    required_room_tags: list[str]
    preferred_room_tags: list[str]
    prohibited_room_tags: list[str]
    undesired_room_tags: list[str]
    def __init__(
        self,
        id: str,
        name: str = ...,
        unavailable_timeslots: list[int] = ...,
        required_timeslot_tags: list[str] = ...,
        preferred_timeslot_tags: list[str] = ...,
        prohibited_timeslot_tags: list[str] = ...,
        undesired_timeslot_tags: list[str] = ...,
        required_room_tags: list[str] = ...,
        preferred_room_tags: list[str] = ...,
        prohibited_room_tags: list[str] = ...,
        undesired_room_tags: list[str] = ...,
    ) -> None: ...

class Talk:
    code: str
    title: str
    talk_type: int
    speakers: list[int]
    theme_track_tags: list[str]
    sector_tags: list[str]
    audience_types: list[str]
    audience_level: int
    content_tags: list[str]
    language: str
    required_timeslot_tags: list[str]
    preferred_timeslot_tags: list[str]
    prohibited_timeslot_tags: list[str]
    undesired_timeslot_tags: list[str]
    required_room_tags: list[str]
    preferred_room_tags: list[str]
    prohibited_room_tags: list[str]
    undesired_room_tags: list[str]
    mutually_exclusive_talks_tags: list[str]
    prerequisite_talks: list[int]
    favorite_count: int
    crowd_control_risk: int
    slot_room: int
    pinned: bool
    def __init__(
        self,
        code: str,
        title: str = ...,
        talk_type: int = ...,
        speakers: list[int] = ...,
        theme_track_tags: list[str] = ...,
        sector_tags: list[str] = ...,
        audience_types: list[str] = ...,
        audience_level: int = ...,
        content_tags: list[str] = ...,
        language: str = ...,
        favorite_count: int = ...,
        crowd_control_risk: int = ...,
        prerequisite_talks: list[int] = ...,
        mutually_exclusive_talks_tags: list[str] = ...,
        required_timeslot_tags: list[str] = ...,
        preferred_timeslot_tags: list[str] = ...,
        prohibited_timeslot_tags: list[str] = ...,
        undesired_timeslot_tags: list[str] = ...,
        required_room_tags: list[str] = ...,
        preferred_room_tags: list[str] = ...,
        prohibited_room_tags: list[str] = ...,
        undesired_room_tags: list[str] = ...,
        slot_room: int = ...,
        pinned: bool = ...,
    ) -> None: ...

class ConferenceSchedule:
    name: str
    talk_types: list[str]
    timeslots: list[Timeslot]
    rooms: list[Room]
    speakers: list[Speaker]
    talks: list[Talk]
    minimum_consecutive_talks_pause_in_minutes: int
    @property
    def score(self) -> Score: ...
    @property
    def prepared(self) -> bool: ...
    def __init__(
        self,
        name: str,
        talk_types: list[str],
        timeslots: list[Timeslot],
        rooms: list[Room],
        speakers: list[Speaker],
        talks: list[Talk],
        minimum_consecutive_talks_pause_in_minutes: int = ...,
    ) -> None: ...
    def timeslot_count(self) -> int: ...
    def room_count(self) -> int: ...
    def talk_count(self) -> int: ...
    def slot_room_count(self) -> int: ...
    def slot_room_of(self, timeslot_index: int, room_index: int) -> int: ...
    def timeslot_index_of(self, slot_room: int) -> int: ...
    def room_index_of(self, slot_room: int) -> int: ...
    def assignment(self) -> list[int]: ...
    def set_assignment(self, assignment: list[int]) -> None: ...

def calculate_score(schedule: ConferenceSchedule) -> Score: ...
def prepare(schedule: ConferenceSchedule) -> None: ...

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
        ruin_recreate_max_ruin: int
        descent_weight: float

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

        hot_talk_probability: float
        compatible_value_probability: float

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic, with the size of the problem.
        The automatic length ends on a descent, which takes the last tenth of the limit; one of your own does not."""
        restart_segments: int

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
    def solve(self, schedule: ConferenceSchedule) -> None: ...
    def solve_with_constraints(self, schedule: ConferenceSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.conference_scheduling.constraints). The given list replaces the default
        set; None keeps the default set. A name may be picked several times: each pick is
        its own instance with its own knobs, and the instances add up."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case):
    talk_type_incompatibility_cost, room_unavailability_cost, room_conflict_cost, ...,
    language_diversity_cost (37). The same names optimaru.conference_scheduling.constraints uses."""

def constraint_costs(
    schedule: ConferenceSchedule, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight/exponent/offset/level: every
    constraint is global, so "costs" holds one total. {key: {"costs": [total],
    "weight": float, "exponent": float, "offset": float, "clip": bool,
    "global": True, "level": "hard" | "soft", "reward": bool, "level_flippable": bool,
    "name": str, "label": str, "default_weight": float, "default_level": str}}.
    None = the default constraints; a pick list (as for solve) scores exactly those
    picks, each entry carrying its pick's knobs, the k-th pick of a name keyed
    "<name>#<k>" from the second on. The three *_diversity_cost rewards report a
    total <= 0 (reward=True, level_flippable=False). optimaru.conference_scheduling.constraints.score()
    turns it into a score. The only per-constraint surface."""

def recommend_placements(
    schedule: ConferenceSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a talk code, best first (optimaru._placements): "value" (a (timeslot
    id, room id) pair), "score", "score_change" and "constraints". Read-only."""

def explain_placements(schedule: ConferenceSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
    """The constraint catalog, in list_constraints() order: 17 hard and 20 soft
    constraints at their default weights (talk_type_incompatibility_cost hard
    100000, ..., language_diversity_cost soft 10). Every one is scored by default
    (default_enabled); the three *_diversity_cost rewards have reward=True and
    level_flippable=False, every other constraint flips both ways.

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
