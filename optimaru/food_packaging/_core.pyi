"""Type stubs of the food-packaging C++ solver.

The score has three levels, hard / medium / soft. The engine folds medium into soft at 10^10 per unit, which
keeps the order of the levels while |soft| < 10^10 and |medium| < 9 * 10^5. Medium weights are in medium units
(minutes).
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
        """True when no hard constraint is violated (hard >= 0)."""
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
        """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
        docs/move-libraries.md.
        """
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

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
        """The probability that a swap partner or an insertion point is drawn from the jobs with a cheap changeover
        (the cleanup matrix) instead of from all (0.8; 0 = off).
        """
        nearby_size: int
        """The number of nearby jobs kept per job (10)."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(8 * unpinned job count, 400, 3200). A stalled search restarts with twice the
        history while the next stage fits in the budget, unless the solve starts from a given solution. The
        automatic length ends on a descent over the last tenth of the limit; one you set does not.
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
        operator_rounds: int
        """How many searches share the time limit, one after the other. The operators are reassigned after each,
        and every parallel start goes on from the best plan so far. 0 = automatic: one search, or five when the
        solve goes on from a given plan whose lines share operators. A step limit counts for each search.
        """
        on_new_best: Callable[[int, Score], None] | None
        """Called on every new best solution with (step, score). The score has the three levels of the final
        schedule.score.
        """

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: PackagingSchedule) -> None: ...
    def solve_with_constraints(self, schedule: PackagingSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (optimaru.food_packaging.constraints) instead of the
        default set; None = the defaults. A name may be picked several times, each pick with its own knobs, and
        the picks add up. schedule.score reports each term on the level its pick gave it.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order: the unit constraints, then the globals."""

def constraint_costs(schedule: PackagingSchedule, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "units": [...], "medium_fold": {"kind": "into_soft", "unit":
    1e10}}}.

    "costs" has one entry per list (the lines in order, then the unassigned pool), or one total for a global
    constraint. "units", missing on a global, are the lines a constraint evaluates: every line, never the pool.
    "medium_fold" is on every entry.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.food_packaging.constraints.score()` turns it
    into a score.
    """

def recommend_placements(
    schedule: PackagingSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a job id, best first: "list" (a line id; unassigned jobs are the pool),
    "positions" (counted after the line's pinned jobs), "score", "score_change" and "constraints". Read-only.
    """

def explain_placements(schedule: PackagingSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """For each placed one, the score with it taken out (to the unassigned pool where there is one), by constraint.
    For each unplaced one, its best place and "blocked_by". Read-only.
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
