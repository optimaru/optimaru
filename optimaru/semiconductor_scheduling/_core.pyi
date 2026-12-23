"""Type stubs for `optimaru.semiconductor_scheduling._core` — the semiconductor fab C++ solver.

The schedule object holds the solution. Its search state is one assignment-shape decision value per
operation row (``rank * K + slot``: a decode priority and a machine option), which the
serial schedule-generation decoder turns into ``assignments``. Facts are indices into the
schedule's lists (machines, auxiliary resources, lots, a lot's operations).

Score (hard/soft, lexicographic), at the default weights: hard = -(the 14 hard
constraints' raw costs), soft = -(preference + min batch size + load imbalance +
10 * weighted tardiness + cycle time + makespan). The weights are the C++ components'
defaults (constraint_info()); the schedule carries none.
"""

from collections.abc import Callable, Iterable, Iterator, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """(hard, soft), compared lexicographically; also iterable and indexable as a pair."""

    def __init__(self, hard: int = 0, soft: float = 0.0) -> None: ...
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when hard >= 0: no hard constraint is violated."""
    def __len__(self) -> int: ...
    def __iter__(self) -> Iterator[int | float]: ...
    def __getitem__(self, index: int) -> int | float: ...
    def __lt__(self, other: object) -> bool: ...
    def __le__(self, other: object) -> bool: ...
    def __gt__(self, other: object) -> bool: ...
    def __ge__(self, other: object) -> bool: ...

class TimeWindow:
    """[start, end), end > start >= 0."""

    def __init__(self, start: int, end: int) -> None: ...
    @property
    def start(self) -> int: ...
    @property
    def end(self) -> int: ...

class Machine:
    def __init__(
        self,
        id: str,
        group: str,
        batch_capacity: int = 1,
        minimum_batch_size: int = 1,
        unavailable: list[TimeWindow] = ...,
    ) -> None: ...
    @property
    def id(self) -> str: ...
    @property
    def group(self) -> str: ...
    @property
    def batch_capacity(self) -> int: ...
    @property
    def minimum_batch_size(self) -> int: ...
    @property
    def unavailable(self) -> list[TimeWindow]: ...

class AuxiliaryResource:
    def __init__(self, id: str, capacity: int = 1, unavailable: list[TimeWindow] = ...) -> None: ...
    @property
    def id(self) -> str: ...
    @property
    def capacity(self) -> int: ...
    @property
    def unavailable(self) -> list[TimeWindow]: ...

class MachineOption:
    def __init__(self, machine: int, duration: int, preference_cost: int = 0) -> None: ...
    @property
    def machine(self) -> int: ...
    @property
    def duration(self) -> int: ...
    @property
    def preference_cost(self) -> int: ...

class Operation:
    def __init__(
        self,
        id: str,
        family: str,
        eligible_machines: list[MachineOption],
        required_resources: list[int] = ...,
        min_queue_time: int = 0,
        max_queue_time: int | None = None,
    ) -> None: ...
    @property
    def id(self) -> str: ...
    @property
    def family(self) -> str: ...
    @property
    def eligible_machines(self) -> list[MachineOption]: ...
    @property
    def required_resources(self) -> list[int]:
        """Indices into auxiliary_resources; a resource listed twice is used twice."""
    @property
    def min_queue_time(self) -> int: ...
    @property
    def max_queue_time(self) -> int | None: ...

class Lot:
    def __init__(
        self,
        id: str,
        product: str,
        release_time: int,
        due_time: int,
        priority: int = 1,
        max_cycle_time: int | None = None,
        *,
        operations: list[Operation],
    ) -> None: ...
    @property
    def id(self) -> str: ...
    @property
    def product(self) -> str: ...
    @property
    def release_time(self) -> int: ...
    @property
    def due_time(self) -> int: ...
    @property
    def priority(self) -> int: ...
    @property
    def max_cycle_time(self) -> int | None: ...
    @property
    def operations(self) -> list[Operation]: ...

class SetupTime:
    def __init__(self, machine_group: str, from_family: str, to_family: str, duration: int) -> None: ...
    @property
    def machine_group(self) -> str: ...
    @property
    def from_family(self) -> str: ...
    @property
    def to_family(self) -> str: ...
    @property
    def duration(self) -> int: ...

class TransportTime:
    def __init__(self, from_group: str, to_group: str, duration: int) -> None: ...
    @property
    def from_group(self) -> str: ...
    @property
    def to_group(self) -> str: ...
    @property
    def duration(self) -> int: ...

class Assignment:
    """One operation (lot index, route position) on a machine index, [start, end)."""

    def __init__(
        self, lot: int, operation: int, machine: int, start: int, end: int, batch_id: str | None = None
    ) -> None: ...
    @property
    def lot(self) -> int: ...
    @property
    def operation(self) -> int: ...
    @property
    def machine(self) -> int: ...
    @property
    def start(self) -> int: ...
    @property
    def end(self) -> int: ...
    @property
    def batch_id(self) -> str | None: ...

class SemiconductorSchedule:
    """Problem and solution in one object. The constructor validates (ValueError) like the Pydantic model.
    Facts are read-only copies; `assignments` may be replaced (validated; clears the score)."""

    def __init__(
        self,
        machines: list[Machine],
        auxiliary_resources: list[AuxiliaryResource] = ...,
        setup_times: list[SetupTime] = ...,
        transport_times: list[TransportTime] = ...,
        *,
        lots: list[Lot],
        pinned_assignments: list[Assignment] = ...,
        assignments: list[Assignment] = ...,
        warm_start: bool = False,
    ) -> None: ...
    @property
    def machines(self) -> list[Machine]: ...
    @property
    def auxiliary_resources(self) -> list[AuxiliaryResource]: ...
    @property
    def setup_times(self) -> list[SetupTime]: ...
    @property
    def transport_times(self) -> list[TransportTime]: ...
    @property
    def lots(self) -> list[Lot]: ...
    @property
    def pinned_assignments(self) -> list[Assignment]: ...
    assignments: list[Assignment]
    warm_start: bool
    """Start the next solve from `assignments`; reset to False by the solve."""
    @property
    def makespan(self) -> int: ...
    @property
    def total_weighted_tardiness(self) -> int: ...
    @property
    def total_cycle_time(self) -> int: ...
    @property
    def score(self) -> Score: ...
    @property
    def scored(self) -> bool:
        """False until calculate_score or a solve set score / makespan / totals."""
    def row_count(self) -> int: ...
    @property
    def max_option_count(self) -> int: ...

def calculate_score(schedule: SemiconductorSchedule, constraints: Iterable[Any] | None = None) -> Score:
    """Score schedule.assignments as given (None = the default constraints, else the picks,
    a name picked several times once per pick) and store score, makespan,
    total_weighted_tardiness and total_cycle_time."""

class AcceptorType:
    HILL_CLIMBING: AcceptorType
    LATE_ACCEPTANCE: AcceptorType
    ENTITY_TABU: AcceptorType
    SIMULATED_ANNEALING: AcceptorType
    GREAT_DELUGE: AcceptorType
    STEP_COUNTING_HILL_CLIMBING: AcceptorType
    RECORD_TO_RECORD_TRAVEL: AcceptorType
    @property
    def name(self) -> str: ...
    @property
    def value(self) -> int: ...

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
        docs/extending.md, "Constructions of your own"."""
        portfolio_seconds: float
        """"best": the wall time all constructions of a start may take together. 0 = a
        tenth of the time limit. "best" depends on the clock, so it is not reproducible for a
        seed; "rotate" is, as long as the construction finishes within the time limit."""

    construction: Construction
    """The first solution s0."""

    class Stop:
        """``config.stop``: When the search stops: the first limit reached."""

        time_limit_seconds: float
        """Wall-clock budget (30 s); 0 returns the start as is."""
        unimproved_time_limit_seconds: float
        step_limit: int
        """0 = no limit."""
        unimproved_step_limit: int
        target_score: tuple[int, float]
        """(hard, soft): stop once bestScore >= this; (0, -inf) stops at the first feasible."""

    stop: Stop
    """When the search stops: the first limit reached."""

    class Perturbation:
        """``config.perturbation``: When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

        enabled: bool
        """Off: a recreate evaluates every value of every ruined row, each one a decode."""
        unimproved_steps: int
        min_ruin_fraction: float
        max_ruin_fraction: float
        max_ruin_count: int
        polish_steps: int

    perturbation: Perturbation
    """When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        priority_swap: bool
        """Swap the priorities of two operations (machines kept)."""
        share: float
        """Share of the steps the built-in strategies leave that may draw the priority swap (half of it: the other half stays with the small moves)."""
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
        """The engine's whole-value swap; off (0) by default."""

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        machine_move_probability: float
        """Share of change moves that switch a row's machine (the rest shift its priority)."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        rule: AcceptorType
        """SIMULATED_ANNEALING by default."""
        entity_tabu_size: int
        """ENTITY_TABU: for how many steps a moved entity stays tabu (7 by default; >= 0)."""
        simulated_annealing_starting_temperature: tuple[int, float]
        """SIMULATED_ANNEALING's (hard, soft) starting temperature, cooling to 0 over the solve.
        (0, 0), the default, = auto: hard 0, soft = simulated_annealing_temperature_fraction x
        |start soft| (at least 1)."""
        simulated_annealing_temperature_fraction: float
        """The auto temperature's fraction of the start's |soft| (0.01 by default; > 0)."""
        great_deluge_water_level_step: tuple[int, float]
        """GREAT_DELUGE: how much the (hard, soft) water level, which starts at the start's score,
        rises per step. (0, 0), the default, leaves it there: only moves that keep the score at or
        above the start's are taken."""
        step_counting_hill_climbing_size: int
        """STEP_COUNTING_HILL_CLIMBING: the bar is reset to the current score every this many
        steps (400 by default; > 0)."""
        record_to_record_start_gap: float
        """RECORD_TO_RECORD_TRAVEL: the gap below the best score that is still accepted at the
        start of the solve, as a fraction of the start's |soft| (0.02 by default; >= 0)."""
        record_to_record_end_gap: float
        """RECORD_TO_RECORD_TRAVEL: the same gap at the end of the solve (0.0 by default; >= 0);
        the gap shrinks from the start gap to this one."""
        late_acceptance_size: int
        """LATE_ACCEPTANCE: 0 = auto: clamp(16 * operation rows, 400, 3200)."""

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
        """Independent starts, one thread each (seed + i); the strictly best wins. The
        constraints path runs one start."""
        full_assert: bool
        on_new_best: Callable[[int, Score], None] | None

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Simulated annealing over the decoded search state. Solves IN PLACE: assignments, score,
    makespan, totals; warm_start = False. If the solve raises (RuntimeError when the decoder
    gives up, OverflowError past int64), the schedule keeps its assignments and scores them
    as before."""

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: SemiconductorSchedule) -> None: ...
    def solve_with_constraints(self, schedule: SemiconductorSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """The same search scored by a caller-chosen constraint set (single start); the
        list replaces the defaults, None keeps them. A name may be picked several times:
        each pick is its own instance with its own knobs (its level included), and the
        instances add up. There is no medium level: level="medium" raises ValueError."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case): the
    names optimaru.semiconductor_scheduling.constraints uses."""

def constraint_costs(
    schedule: SemiconductorSchedule, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint on schedule.assignments, before
    weight/exponent/offset/level: {key: {"costs": [total], "weight": float,
    "exponent": float, "offset": float, "clip": bool, "global": True,
    "level": "hard" | "soft", "reward": bool, "level_flippable": bool, "name": str,
    "label": str, "default_weight": float, "default_level": str}}, "level" being the
    level in effect (the pick's, or the default) and "hard" the same as level == "hard".
    Every constraint is global, so "costs" holds one element. None = the default
    constraints; a pick list (as for solve) scores exactly those picks, each entry
    carrying its pick's knobs, the k-th pick of a name keyed "<name>#<k>" from the
    second on. optimaru.semiconductor_scheduling.constraints.score() turns it into a score."""

def recommend_placements(
    schedule: SemiconductorSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """Raises NotImplementedError: semiconductor scheduling scores the assignments as given; its
    decision values are decode priorities, not places."""

def explain_placements(schedule: SemiconductorSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """Raises NotImplementedError: semiconductor scheduling scores the assignments as given; its
    decision values are decode priorities, not places."""

def constraint_items(schedule: SemiconductorSchedule) -> dict[str, list[int]]:
    """Per-item raw costs (one item per lot, route pair, machine, window, ...)."""

class ConstraintInfo(NamedTuple):
    """One constraint-catalog row, read off the C++ default assembly."""

    name: str
    default_level: Literal["hard", "medium", "soft"]
    default_weight: float
    level_flippable: bool
    reward: bool
    default_enabled: bool

def constraint_info() -> list[ConstraintInfo]:
    """The constraint catalog, in list_constraints() order: the first 14 hard at weight 1,
    then machine_preference_cost, min_batch_size_cost, machine_load_imbalance_cost (soft,
    1), weighted_tardiness_cost (soft, 10), cycle_time_cost and makespan_cost (soft, 1); all
    flippable, none a reward, all scored by default (default_enabled).

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""

def default_choices(schedule: SemiconductorSchedule) -> list[int]:
    """Per operation row, the option with the least (preference cost, duration)."""

def seed_state(schedule: SemiconductorSchedule, choices: list[int]) -> tuple[list[int], list[int]]:
    """schedule.assignments as a (choices, ranks) state: a seeded row takes the LAST option
    with its machine and duration; ranks follow (unseeded last, seeded start, row)."""

def decode(schedule: SemiconductorSchedule, choices: list[int], ranks: list[int]) -> list[Assignment]:
    """The serial schedule-generation decoder; choices are used modulo the option count."""
