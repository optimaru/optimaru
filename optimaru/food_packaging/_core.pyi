"""Typed stubs for the pybind11 extension optimaru.food_packaging._core.

Score convention (three levels, hard / medium / soft; all penalties), at
the default weights (the C++ components' kDefaultWeight, see constraint_info()):
  hard   1. max_end_time_cost                minutes past Job.max_end_time, x -1
  hard   2. operator_cleaning_conflict_cost  overlapping cleaning minutes on lines of one
                                             operator, x -1 (global)
  medium 3. after_ideal_end_time_cost        minutes past Job.ideal_end_time, x -1
                                             (medium units)
  medium 4. unassigned_jobs_cost             duration minutes of jobs on no line, x -1
                                             (medium units, global)
  soft   5. squared_makespan_cost            (end of a line's last job - line start)^2,
                                             x -1

Internally the engine uses Score(int64 hard, double soft), mapped as
`engine.soft = medium * 10**10 + soft` (the domain's medium fold, "into_soft" with unit
10**10; level priority holds while |soft| < 10**10 and |medium| < 9 * 10**5; see
cpp/fp/model/domain.hpp). Medium weights are in medium units: the two medium
constraints' default weight is 1, not 10**10.
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    def __init__(self, hard: int = 0, medium: int = 0, soft: int = 0) -> None: ...
    @property
    def hard(self) -> int: ...
    @property
    def medium(self) -> int: ...
    @property
    def soft(self) -> int: ...
    def is_feasible(self) -> bool:
        """True when hard >= 0: no hard constraint is violated."""
    def __eq__(self, other: object) -> bool: ...

class Product:
    id: str
    name: str
    def __init__(self, id: str, name: str) -> None: ...

class Operator:
    id: str
    def __init__(self, id: str) -> None: ...

class Job:
    id: str
    name: str
    product_index: int
    duration_minutes: int
    min_start_minute: int
    ideal_end_minute: int
    max_end_minute: int
    priority: int
    pinned: bool
    def __init__(
        self,
        id: str,
        name: str,
        product_index: int,
        duration_minutes: int,
        min_start_minute: int,
        ideal_end_minute: int,
        max_end_minute: int,
        priority: int = 1,
        pinned: bool = False,
    ) -> None: ...
    @property
    def line_index(self) -> int: ...
    @property
    def start_cleaning_minute(self) -> int | None: ...
    @property
    def start_production_minute(self) -> int | None: ...
    @property
    def end_minute(self) -> int | None: ...

class Line:
    id: str
    name: str
    start_minute: int
    operator_index: int
    jobs: list[int]
    def __init__(
        self,
        id: str,
        name: str,
        start_minute: int,
        operator_index: int = -1,
        jobs: list[int] = ...,
    ) -> None: ...

class PackagingSchedule:
    from_minute: int
    to_minute: int
    products: list[Product]
    cleanup_minutes: list[int]
    operators: list[Operator]
    lines: list[Line]
    jobs: list[Job]
    unassigned_jobs: list[int]
    def __init__(
        self,
        from_minute: int,
        to_minute: int,
        products: list[Product],
        cleanup_minutes: list[int],
        operators: list[Operator],
        lines: list[Line],
        jobs: list[Job],
        unassigned_jobs: list[int] = ...,
    ) -> None: ...
    @property
    def score(self) -> Score: ...
    def line_count(self) -> int: ...
    def cleanup_of(self, previous_product: int, product: int) -> int: ...
    def update_shadow_variables(self) -> None: ...

def calculate_score(schedule: PackagingSchedule) -> Score: ...
def assign_missing_operators(schedule: PackagingSchedule) -> None: ...
def improve_operator_assignment(schedule: PackagingSchedule) -> bool: ...
def generate_demo_data(line_count: int = 5, job_count: int = 100) -> PackagingSchedule: ...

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

        relocate_weight: float
        list_swap_weight: float
        two_opt_weight: float
        or_opt_weight: float
        tail_swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        nearby_probability: float
        """Bias swap partners and relocate insertion points toward cheap-changeover
        neighbors (the cleanup matrix) with this probability; 0.8 by default, 0 = off
        (uniform selection)."""
        nearby_size: int
        """Neighbors kept per job for nearby selection (10 by default)."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = auto: clamp(8 * unpinned job count, 400, 3200). The first stage's length: the search restarts with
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
        operator_rounds: int
        """How many searches share the time limit, one after the other, with the operators
        reassigned after each and every parallel start going on from the best plan so far.
        0 = automatic: one search, and five where the solve goes on from a given plan whose
        lines share operators. A step limit counts for each search."""
        on_new_best: Callable[[int, Score], None] | None
        """Progress callback (steps, best score). The score has the same three levels as the
        final schedule.score: with solve_with_constraints both come from the chosen
        constraints' hard / medium / soft totals, so a soft total of 10^10 or more stays on
        soft instead of spilling into medium."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: PackagingSchedule) -> None: ...
    def solve_with_constraints(self, schedule: PackagingSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.food_packaging.constraints). The given list replaces the default set; None
        keeps the default set. A name may be picked several times: each pick is its own
        instance with its own knobs, its level included, and the instances add up.
        schedule.score reports the three levels the assembly put the terms on (a medium
        constraint with level="soft" lands on soft, a soft one with level="medium" on
        medium)."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case:
    the unit constraints, then the globals operator_cleaning_conflict_cost and
    unassigned_jobs_cost). The same names optimaru.food_packaging.constraints uses."""

def constraint_costs(schedule: PackagingSchedule, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw per-unit cost of every constraint, before weight/exponent/offset/level:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "units": [...],
    "medium_fold": {"kind": "into_soft", "unit": 1e10}}}. Units are the lists (the
    packaging lines in order, then the unassigned pool); a global constraint has one
    entry and no "units". A per-line constraint's "units" are the lines it evaluates
    (every line, never the pool), where a literal offset (clip=False) charges a raw 0.
    None = the default constraints; a pick list (as for solve) scores exactly those
    picks, each entry carrying its pick's knobs, the k-th pick of a name keyed
    "<name>#<k>" from the second on. `medium_fold` is on EVERY entry (the fold belongs
    to the domain), and `optimaru.food_packaging.constraints.score()` applies it. The only
    per-constraint surface."""

def recommend_placements(
    schedule: PackagingSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a job id, best first (optimaru._placements): "list" (a line id;
    positions count after the line's pinned jobs, and the unassigned jobs are the pool) and
    "positions", "score", "score_change" and "constraints". Read-only."""

def explain_placements(schedule: PackagingSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """Per placed one, the score with the element taken out (to the unassigned pool where there is
    one), by constraint; per unplaced one, its best place and "blocked_by". Read-only."""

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
    level and weight (in units of that level; after_ideal_end_time_cost and
    unassigned_jobs_cost are medium, weight 1), whether its level may be flipped,
    whether it is a reward, and whether it is scored when no constraints are given.

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
