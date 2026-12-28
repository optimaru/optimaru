"""Type stubs for `optimaru.maintenance_scheduling._core` — the maintenance-scheduling C++ solver.

The compiled module wraps the C++ domain in `optimaru/maintenance_scheduling/cpp`,
which imports the generic engine in `core/optimaru`.

The two decisions per job (crew, start date) are composite-encoded
into one assignment-shape int variable per entity (Job)::

    crew_date = start_date_index * crew_count + crew_index   # -1 == unassigned

start_date_index indexes the list of weekdays (Mon-Fri) of the calendar [from_date, to_date)
(`MaintenanceSchedule.start_dates()`). All dates are epoch days (days since
1970-01-01), and a job's derived end date is the exclusive end date
reached by advancing duration days while skipping weekends
(`plus_business_days`).

Score convention: `hard` is the sum of constraint-violating days (0 == feasible), `soft` is
the optimization objective. Both are maximized (less negative is better).

Constraints (hard/soft; days are calendar days), at the
default weights:
  hard 1. crew_conflict_cost          -overlapping days per overlapping job pair on the same crew
  hard 2. min_start_date_cost         -1 per day started before min_start_date
  hard 3. max_end_date_cost           -1 per day ended after max_end_date
  soft 4. before_ideal_end_date_cost  -1 per day ended before ideal_end_date
  soft 5. after_ideal_end_date_cost   -1'000'000 per day ended after ideal_end_date
  soft 6. tag_conflict_cost           shared tags x overlapping days of overlapping job pairs
                                      -1'000
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """Two-level score (hard, soft). `hard` is the integer violation sum (0 == feasible); `soft`
    is the objective. Lexicographic comparison (hard first)."""
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when hard >= 0: no hard constraint is violated."""

class Crew:
    """Problem fact: a crew. It can do at most one job per day."""
    def __init__(self, id: str, name: str) -> None: ...
    id: str
    name: str

class Job:
    """A maintenance job to assign. `crew_date` is the decision
    variable (-1 == unassigned), written by the solver. Dates are epoch days."""
    def __init__(
        self,
        id: str,
        name: str,
        duration_in_days: int,
        min_start_date: int | None = None,
        max_end_date: int | None = None,
        ideal_end_date: int | None = None,
        tags: list[str] = ...,
    ) -> None: ...
    id: str
    name: str
    duration_in_days: int
    """Working days (business days, weekends excluded)."""
    min_start_date: int | None
    """inclusive; None = no limit."""
    max_end_date: int | None
    """exclusive; None = no limit."""
    ideal_end_date: int | None
    """exclusive; None = no ideal end date."""
    tags: list[str]
    crew_date: int
    """start_date_index * crew_count + crew_index; -1 == unassigned."""
    pinned: bool
    """If True, crew_date is fixed (it counts in the score but never moves)."""

class MaintenanceSchedule:
    """The problem and its solution: the calendar [from_date, to_date) x crews grid
    (value range) + jobs. solve changes the jobs' `crew_date` and `score` in
    place.

    Note: list attributes such as `jobs` return copies, so to change assignments use
    `set_assignment` or assign the whole list again."""
    def __init__(
        self,
        from_date: int,
        to_date: int,
        crews: list[Crew],
        jobs: list[Job],
    ) -> None: ...
    from_date: int
    to_date: int
    crews: list[Crew]
    jobs: list[Job]
    @property
    def score(self) -> Score: ...
    def crew_count(self) -> int: ...
    def date_count(self) -> int:
        """Size of the start date value range (weekdays in the calendar)."""
    def crew_date_count(self) -> int: ...
    def crew_date_of(self, date_index: int, crew_index: int) -> int: ...
    def date_index_of(self, crew_date: int) -> int: ...
    def crew_index_of(self, crew_date: int) -> int: ...
    def start_dates(self) -> list[int]:
        """Start date value range: the weekday epoch days of [from_date, to_date)."""
    def job_start_date(self, job_index: int) -> int | None:
        """Assigned start epoch day; None when unassigned."""
    def job_end_date(self, job_index: int) -> int | None:
        """Derived end date (exclusive; skips weekends); None when unassigned."""
    def assignment(self) -> list[int]: ...
    def set_assignment(self, assignment: list[int]) -> None: ...

def calculate_score(schedule: MaintenanceSchedule) -> Score:
    """Full recalculation (also stored in schedule.score)."""

def plus_business_days(start_date: int, business_days: int) -> int:
    """The exclusive end epoch day reached by advancing
    business_days while skipping weekends."""

def generate_demo_data(size: str = "SMALL", from_date: int | None = None) -> MaintenanceSchedule:
    """A demo instance (deterministic, seed 17). SMALL: 3 crews/8 weeks/14 jobs,
    LARGE: 5 crews/16 weeks/48 jobs. from_date defaults to next Monday; for reproducible tests
    pass a fixed Monday epoch day."""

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
        """Stop early once bestScore >= (hard, soft). (0, -inf) stops at the first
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
        """Destroy-and-repair as an ordinary acceptor-judged move (the engine's
        strategies.ruin_recreate_weight). 0 (default) = off."""
        ruin_recreate_max_ruin: int
        """Ruin size for the as-a-move form; much smaller than a kick's."""

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own move, and your own in C++ (`libraries`)."""

        insert_job: bool
        """Enable InsertJobMove: a job goes to another date, on its crew or another, and the crew's
        jobs in its way make room, later ones by going later and earlier ones by going earlier."""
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

        window_value_probability: float
        """Probability that a change move draws a date from the job's own [minStart, idealEnd]
        start window. 0 draws uniformly from all of (date x crew)."""
        hot_job_probability: float
        """Probability of seeding a move with a job currently caught in tag_conflict_cost."""
        free_crew_candidates: int
        """Random crews a guided change move tries to find one free for the whole job
        duration. 0 draws uniformly."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = auto: clamp(8 * jobs, 400, 3200). The first stage's length: the search restarts with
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
        """If True, re-checks incremental == full on every move (for debugging; very
        slow)."""
        on_new_best: Callable[[int, Score], None] | None

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: MaintenanceSchedule) -> None:
        """Solves in place: writes jobs[*].crew_date and schedule.score.
        Pinned jobs keep their assignment."""

    def solve_with_constraints(self, schedule: MaintenanceSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.maintenance_scheduling.constraints). The given list replaces the default set; None
        keeps the default set. A name may be picked several times: each pick is its own
        instance with its own knobs, and the instances add up."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (snake_case; the four per-job unit
    constraints first, the two global ones after them): min_start_date_cost,
    max_end_date_cost, before_ideal_end_date_cost, after_ideal_end_date_cost,
    crew_conflict_cost, tag_conflict_cost.
    The same names optimaru.maintenance_scheduling.constraints uses."""

def constraint_costs(
    schedule: MaintenanceSchedule, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight/exponent/offset/level rounding:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}. The four date constraints list one
    cost per (start date, crew) cell, an empty cell included; the two global conflict
    constraints one total. None = the default constraints; a pick list (as for solve) scores
    exactly those picks, each entry carrying its pick's knobs, the k-th pick of a name
    keyed "<name>#<k>" from the second on.
    `optimaru.maintenance_scheduling.constraints.score()` takes these and produces a score."""

def recommend_placements(
    schedule: MaintenanceSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a job id, best first (optimaru._placements): "value" (a (crew id,
    start date) pair), "score", "score_change" and "constraints". Read-only."""

def explain_placements(schedule: MaintenanceSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
    """The constraint catalog, in list_constraints() order:
    min_start_date_cost (hard, 1), max_end_date_cost (hard, 1),
    before_ideal_end_date_cost (soft, 1), after_ideal_end_date_cost (soft, 1'000'000),
    crew_conflict_cost (hard, 1), tag_conflict_cost (soft, 1'000); all flippable, none
    a reward, all scored by default (default_enabled).

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
