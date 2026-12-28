"""Type stubs of the maintenance-scheduling C++ solver.

The decision per job is `Job.crew_date`, a start date and a crew in one integer::

    crew_date = start_date_index * crew_count + crew_index   (-1 = unassigned)

start_date_index is an index into `MaintenanceSchedule.start_dates()`, the weekdays (Mon-Fri) in [from_date,
to_date). All dates are epoch days (days since 1970-01-01). A job's end date is exclusive: its start plus
duration_in_days working days, weekends skipped (`plus_business_days`). The costs count calendar days.

`hard` is 0 when the schedule is feasible, `soft` is what the search optimizes; closer to 0 is better.
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """The score. `hard` is the sum of violations (0 = feasible), `soft` the objective. Hard is compared first."""
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Crew:
    """A crew. It does at most one job per day."""
    def __init__(self, id: str, name: str) -> None: ...
    id: str
    name: str

class Job:
    """A maintenance job. `crew_date` is the decision (-1 = unassigned). Dates are epoch days."""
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
    """Working days (weekends excluded)."""
    min_start_date: int | None
    """Inclusive; None = no limit."""
    max_end_date: int | None
    """Exclusive; None = no limit."""
    ideal_end_date: int | None
    """Exclusive; None = no ideal end date."""
    tags: list[str]
    crew_date: int
    """start_date_index * crew_count + crew_index (-1 = unassigned)."""
    pinned: bool
    """Keeps crew_date fixed. The job still counts in the score."""

class MaintenanceSchedule:
    """The problem and its solution: a calendar [from_date, to_date), crews and jobs. A solve changes the jobs'
    `crew_date` and `score`.

    `jobs` and the other lists return copies: write the decisions with `set_assignment`, or assign the whole
    list again.
    """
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
        """The number of start dates (weekdays in the calendar)."""
    def crew_date_count(self) -> int: ...
    def crew_date_of(self, date_index: int, crew_index: int) -> int: ...
    def date_index_of(self, crew_date: int) -> int: ...
    def crew_index_of(self, crew_date: int) -> int: ...
    def start_dates(self) -> list[int]:
        """The start dates: the weekdays in [from_date, to_date), as epoch days."""
    def job_start_date(self, job_index: int) -> int | None:
        """The start epoch day; None when unassigned."""
    def job_end_date(self, job_index: int) -> int | None:
        """The end date (exclusive, weekends skipped); None when unassigned."""
    def assignment(self) -> list[int]: ...
    def set_assignment(self, assignment: list[int]) -> None: ...

def calculate_score(schedule: MaintenanceSchedule) -> Score:
    """The score at the default constraints, also stored in schedule.score."""

def plus_business_days(start_date: int, business_days: int) -> int:
    """The exclusive end epoch day after business_days working days from start_date, weekends skipped."""

def generate_demo_data(size: str = "SMALL", from_date: int | None = None) -> MaintenanceSchedule:
    """A demo instance (always the same). SMALL: 3 crews, 8 weeks, 14 jobs; LARGE: 5 crews, 16 weeks, 48 jobs.
    from_date defaults to next Monday; pass a fixed Monday (epoch day) for reproducible tests.
    """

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
        """Ruin and recreate as an ordinary move, judged by the acceptance rule. 0 (default) = off."""
        ruin_recreate_max_ruin: int
        """Ruin size for the as-a-move form; much smaller than a kick's."""

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own move, and your own in C++ (`libraries`)."""

        insert_job: bool
        """InsertJobMove: a job goes to another date, on its crew or another one, and the crew's jobs in its way
        are pushed earlier or later.
        """
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
        docs/move-libraries.md.
        """
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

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
        """The probability that a change move draws a date from the job's own window, from its min start to its
        ideal end. 0 = always from all (date, crew) pairs.
        """
        hot_job_probability: float
        """The probability that a move starts from a job in a tag conflict."""
        free_crew_candidates: int
        """How many random crews a guided change move tries to find one that is free for the whole job. 0 = any
        crew.
        """

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(8 * jobs, 400, 3200). A stalled search restarts with twice the history while the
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
        """Check every incremental score against a full recompute (debugging, very slow)."""
        on_new_best: Callable[[int, Score], None] | None

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: MaintenanceSchedule) -> None:
        """Solves in place: writes jobs[*].crew_date and schedule.score. Pinned jobs keep their assignment."""

    def solve_with_constraints(self, schedule: MaintenanceSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given instead of the default set; None = the defaults. A name
        may be picked several times, each pick with its own knobs, and the picks add up.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(
    schedule: MaintenanceSchedule, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}.

    "costs" has one entry per (start date, crew) cell for the four date constraints, empty cells included, and
    one total for the two conflict constraints.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.maintenance_scheduling.constraints.score()`
    turns it into a score.
    """

def recommend_placements(
    schedule: MaintenanceSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a job id, best first: "value" (a (crew id, start date) pair), "score",
    "score_change" and "constraints". Read-only.
    """

def explain_placements(schedule: MaintenanceSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
