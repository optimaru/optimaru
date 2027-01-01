"""Type stubs of the project-job-scheduling C++ solver.

The only decision is `Allocation.mode_delay`, the execution mode and the delay in one integer::

    -1                                  unassigned (uses no resource, takes no time)
    delay * max_mode_count + mode_slot  (mode index = mode_slot % the job's mode count, so
                                        every value is valid for every job)

The dates follow from it: `calculate_score` and `Solver.solve` fill them in.

The score has three levels, hard / medium / soft. The engine folds medium into soft at 10^9 per unit, which
keeps the order of the levels while |soft| < 10^9. Medium weights are in medium units (days).
"""

from collections.abc import Callable, Iterable, Sequence
from enum import Enum
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """Hard / medium / soft, compared in that order. Hard 0 = feasible."""
    @property
    def hard(self) -> int: ...
    @property
    def medium(self) -> int: ...
    @property
    def soft(self) -> int: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class JobType(Enum):
    SOURCE = ...
    STANDARD = ...
    SINK = ...

class Project:
    """A project. release_date only shifts the end of its critical path (project_delay_cost); it does not hold back
    the start.
    """
    def __init__(self, id: str, release_date: int = 0, critical_path_duration: int = 0) -> None: ...
    id: str
    release_date: int
    critical_path_duration: int
    def critical_path_end_date(self) -> int:
        """release_date + critical_path_duration."""

class Resource:
    """A resource. The capacity of a renewable one is per day, of any other over the whole horizon. `project` is an
    index, -1 = global; no constraint reads it.
    """
    def __init__(self, id: str, capacity: int, renewable: bool = True, project: int = -1) -> None: ...
    id: str
    capacity: int
    renewable: bool
    project: int

class ResourceRequirement:
    """What an execution mode takes of a resource (an index into ProjectJobSchedule.resources)."""
    def __init__(self, resource: int, requirement: int) -> None: ...
    resource: int
    requirement: int

class ExecutionMode:
    """One execution mode of a job: its duration in days and its resource demand."""
    def __init__(self, id: str, duration: int = 0, resource_requirements: list[ResourceRequirement] = ...) -> None: ...
    id: str
    duration: int
    resource_requirements: list[ResourceRequirement]

class Job:
    """A job of a project (an index), with at least one execution mode. SOURCE and SINK have one of duration 0 by
    convention.
    """
    def __init__(
        self, id: str, project: int, job_type: JobType = ..., execution_modes: list[ExecutionMode] = ...
    ) -> None: ...
    id: str
    project: int
    job_type: JobType
    execution_modes: list[ExecutionMode]

class Allocation:
    """The allocation of one job. `mode_delay` is the decision (see the module docstring).
    `predecessor_allocations` are allocation indices without a cycle. SOURCE and SINK allocations are always
    pinned; `pinned` fixes a STANDARD one.
    """
    def __init__(
        self,
        id: str,
        job: int,
        predecessor_allocations: list[int] = ...,
        mode_delay: int = -1,
        pinned: bool = False,
    ) -> None: ...
    id: str
    job: int
    predecessor_allocations: list[int]
    mode_delay: int
    pinned: bool
    @property
    def predecessors_done_date(self) -> int: ...
    @property
    def start_date(self) -> int: ...
    @property
    def end_date(self) -> int: ...

class ProjectJobSchedule:
    """The problem and its solution. The constructor raises ValueError for an index out of range, a job without
    modes, a precedence cycle and an id used twice.

    `allocations` and the other lists return copies: write the decisions with `set_assignment`.
    """
    def __init__(
        self,
        projects: list[Project],
        resources: list[Resource],
        jobs: list[Job],
        allocations: list[Allocation],
        delay_range_size: int = 500,
    ) -> None: ...
    @property
    def projects(self) -> list[Project]: ...
    @property
    def resources(self) -> list[Resource]: ...
    @property
    def jobs(self) -> list[Job]: ...
    @property
    def allocations(self) -> list[Allocation]: ...
    @property
    def delay_range_size(self) -> int: ...
    @property
    def score(self) -> Score: ...
    @property
    def max_mode_count(self) -> int: ...
    def allocation_count(self) -> int: ...
    def value_count(self) -> int:
        """The number of values of `mode_delay`: delay_range_size * max_mode_count."""
    def encode_value(self, delay: int, mode_slot: int) -> int:
        """delay * max_mode_count + mode_slot. A mode index of the job is always a valid slot."""
    def delay_of_value(self, value: int) -> int: ...
    def mode_slot_of_value(self, value: int) -> int: ...
    def execution_mode_index_of_value(self, allocation: int, value: int) -> int:
        """The mode index of a value: slot % the job's mode count."""
    def assignment(self) -> list[int]:
        """The current mode_delay per allocation (-1 = unassigned)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write every allocation's mode_delay."""

def calculate_score(schedule: ProjectJobSchedule) -> Score:
    """The score at the default constraints, also stored in schedule.score, with the derived dates updated."""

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
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        serial_schedule: bool
        """SerialScheduleMove: change the order of the schedule (the place of one allocation or a group, or an
        execution mode) and place every allocation again in that order, as early as its predecessors and the
        renewable resources allow. Without it the search changes one delay or mode at a time and stalls early.
        """
        share: float
        """The share of the steps left by the built-in strategies that the serial schedule move and the small moves
        divide equally (0.2: the move has a tenth of them). The move costs a few passes over the schedule.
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

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(16 * allocations, 400, 3200). The automatic length ends on a descent over the last
        tenth of the limit; one you set does not.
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
        """Called on every new best solution with (step, score). The score has the levels of the final
        schedule.score.
        """

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: ProjectJobSchedule) -> None:
        """Solves in place: fills mode_delay, the derived dates and schedule.score. Pinned allocations keep their
        value and need one (ValueError); an unassigned SOURCE or SINK is first set to (first mode, delay 0).
        """

    def solve_with_constraints(self, schedule: ProjectJobSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (optimaru.project_job_scheduling.constraints) instead of
        the default set; None = the defaults. A name may be picked several times, each pick with its own knobs,
        and the picks add up. schedule.score reports each term on the level its pick gave it.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(
    schedule: ProjectJobSchedule, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "medium_fold": {"kind": "into_soft", "unit": 1e9}}}.

    "costs" has one total: all four constraints are global. "medium_fold" is on every entry.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.project_job_scheduling.constraints.score()`
    turns it into a score.
    """

def recommend_placements(
    schedule: ProjectJobSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for an allocation id, best first: "value" (an (execution mode id, delay) pair),
    "score", "score_change" and "constraints". Read-only.
    """

def explain_placements(schedule: ProjectJobSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
