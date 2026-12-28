"""Type stubs for `optimaru.project_job_scheduling._core` — the project-job-scheduling C++ solver.

The compiled module wraps the C++ domain in `optimaru/project_job_scheduling/cpp`,
which imports the generic engine in `core/optimaru`.

The only decision variable is `Allocation.mode_delay` (assignment-shape int) — a composite
encoding of the two decisions per allocation (execution mode, delay∈[0, delay_range_size))::

    -1                                  uninitialized (no resource use;
                                        dates pass through with delay 0/duration 0)
    delay * max_mode_count + mode_slot  real mode index = mode_slot %
                                        the job's mode count — every value of
                                        the global range is valid for every
                                        job

The dates (predecessors_done_date → start_date → end_date) are derived state:
`calculate_score` / `Solver.solve` recompute and fill them in topological order.

Score convention (hard / medium / soft levels; all penalties), at
the default weights (the C++ components' kDefaultWeight, see constraint_info()):
  hard   1. non_renewable_resource_capacity_cost  total use per non-renewable resource
                                                  above capacity: -(excess) (global)
  hard   2. renewable_resource_capacity_cost      use per renewable resource x day
                                                  above capacity: -(excess) (global)
  medium 3. project_delay_cost                    SINK end date - critical path end date
                                                  (positive only): -(sum of delays)
                                                  (medium units, global)
  soft   4. makespan_cost                         -(latest SINK end date) (global)

Internally the engine uses Score(int64 hard, double soft), mapped as
`engine.soft = medium * 10**9 + soft` (the domain's medium fold, "into_soft" with unit
10**9; level priority holds while |soft| < 10**9; see cpp/pjs/model/domain.hpp for
the exact rules). Medium weights are in medium units: project_delay_cost's default
weight is 1, not 10**9.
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

class JobType(Enum):
    SOURCE = ...
    STANDARD = ...
    SINK = ...

class Project:
    """Problem fact: a project. release_date is only the reference of the
    project_delay_cost constraint (it does not force the start)."""
    def __init__(self, id: str, release_date: int = 0, critical_path_duration: int = 0) -> None: ...
    id: str
    release_date: int
    critical_path_duration: int
    def critical_path_end_date(self) -> int:
        """release_date + critical_path_duration."""

class Resource:
    """Problem fact: a resource. Renewable capacity is per day, otherwise for the whole
    horizon. `project` is an index into ProjectJobSchedule.projects, -1 == global
    (informational — constraints only look at capacity/renewable)."""
    def __init__(self, id: str, capacity: int, renewable: bool = True, project: int = -1) -> None: ...
    id: str
    capacity: int
    renewable: bool
    project: int

class ResourceRequirement:
    """Resource demand of an execution mode. `resource` is an index into
    ProjectJobSchedule.resources."""
    def __init__(self, resource: int, requirement: int) -> None: ...
    resource: int
    requirement: int

class ExecutionMode:
    """One execution mode of a job (duration + resource demand)."""
    def __init__(self, id: str, duration: int = 0, resource_requirements: list[ResourceRequirement] = ...) -> None: ...
    id: str
    duration: int
    resource_requirements: list[ResourceRequirement]

class Job:
    """Problem fact: a job. `project` is an index; every job needs at least one
    execution mode (SOURCE/SINK have one zero-duration mode by convention)."""
    def __init__(
        self, id: str, project: int, job_type: JobType = ..., execution_modes: list[ExecutionMode] = ...
    ) -> None: ...
    id: str
    project: int
    job_type: JobType
    execution_modes: list[ExecutionMode]

class Allocation:
    """The allocation of one job (1:1 with jobs). `mode_delay` is the
    decision variable (see the encoding in the module docstring), written by the solver.
    `predecessor_allocations` are predecessor allocation indices (must be acyclic).
    SOURCE/SINK allocations are always pinned; `pinned` also fixes a STANDARD one."""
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
    """The problem and its solution. The constructor validates the instance (index ranges, jobs
    without modes, predecessor graph cycles, an id used twice among the projects, the
    resources, the jobs or the allocations -> ValueError). solve changes the allocations'
    `mode_delay`, the derived dates and `score` in place.

    Note: list attributes such as `allocations` return copies, so use
    `set_assignment` to change assignments."""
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
        """delay_range_size * max_mode_count (size of the assignment-shape value range)."""
    def encode_value(self, delay: int, mode_slot: int) -> int:
        """delay * max_mode_count + mode_slot. A job's mode index is always a
        valid slot."""
    def delay_of_value(self, value: int) -> int: ...
    def mode_slot_of_value(self, value: int) -> int: ...
    def execution_mode_index_of_value(self, allocation: int, value: int) -> int:
        """slot % the job's mode count (composite value -> real mode index)."""
    def assignment(self) -> list[int]:
        """Current mode_delay value per allocation (the solution)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Bulk-write the decision variable (`allocations` returns copies, so writing
        individual elements has no effect)."""

def calculate_score(schedule: ProjectJobSchedule) -> Score:
    """Full recompute of the hard / medium / soft score; also refreshes the derived dates
    (predecessors_done_date/start_date/end_date) (also stored in schedule.score)."""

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
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        serial_schedule: bool
        """Enable SerialScheduleMove: change the order of the schedule (one allocation's place, a
        group's, or an execution mode) and place every allocation again in that order, each as early
        as its predecessors and the renewable resources allow. Without it the search changes one
        delay or mode at a time and stalls above what the order of the allocations allows."""
        share: float
        """Share of the steps the built-in strategies leave that is divided equally between the
        serial schedule move and the small moves together (at the default 0.2 the move has a tenth
        of them). The move makes a few passes over the schedule where a built-in move changes one
        value."""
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

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(16 * allocations, 400, 3200).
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
        """Called with (step, score) on every new best solution, in the same levels as
        the final schedule.score of the solve method in use."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: ProjectJobSchedule) -> None:
        """Solves in place: fills allocations[*].mode_delay, the derived dates and
        schedule.score. Pinned allocations (every SOURCE/SINK + user-pinned STANDARD)
        keep their values, and uninitialized pinned allocations are first fixed to
        (first mode, delay 0)."""

    def solve_with_constraints(self, schedule: ProjectJobSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.project_job_scheduling.constraints). The given list replaces the default set; None
        keeps the default set. A name may be picked several times: each pick is its own
        instance with its own knobs, its level included, and the instances add up.
        schedule.score reports the three levels the assembly put the terms on (a medium
        constraint with level="soft" lands on soft, a soft one with level="medium" on
        medium)."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case).
    The same names optimaru.project_job_scheduling.constraints uses."""

def constraint_costs(
    schedule: ProjectJobSchedule, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight/exponent/offset/level:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str,
    "medium_fold": {"kind": "into_soft", "unit": 1e9}}}. All four constraints are
    global, so each "costs" list holds the one total, which exponent / offset / clip
    shape once. None = the default constraints; a pick list (as for solve) scores
    exactly those picks, each entry carrying its pick's knobs, the k-th pick of a name
    keyed "<name>#<k>" from the second on. `medium_fold` is on EVERY entry (the fold
    belongs to the domain), and `optimaru.project_job_scheduling.constraints.score()` applies it."""

def recommend_placements(
    schedule: ProjectJobSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for an allocation id, best first (optimaru._placements): "value" (an
    (execution mode id, delay) pair), "score", "score_change" and "constraints". Read-only."""

def explain_placements(schedule: ProjectJobSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
    level and weight (in units of that level; project_delay_cost is medium, weight 1),
    whether its level may be flipped, whether it is a reward, and whether it is scored
    when no constraints are given.

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
