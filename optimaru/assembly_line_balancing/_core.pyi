"""Type stubs of the assembly-line-balancing C++ solver.

The problem object holds the solution: each task's `station`, a station index (-1 = unassigned). A solve fixes
the number of stations it searches at max(task count, 1 + max station) after its construction (`station_count`).
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Task:
    """One task with its processing time and station domain."""

    def __init__(
        self,
        id: str,
        duration: int,
        min_station: int = 0,
        max_station: int | None = None,
        fixed_station: int | None = None,
        forbidden_stations: list[int] = ...,
        station: int = -1,
    ) -> None: ...
    id: str
    duration: int
    min_station: int
    max_station: int | None
    fixed_station: int | None
    forbidden_stations: list[int]
    station: int
    """The decision: a station index; -1 = unassigned."""
    def is_assigned(self) -> bool: ...

class Precedence:
    """`before` (a task index) must not be on a later station than `after`."""

    def __init__(self, before: int, after: int) -> None: ...
    before: int
    after: int

class TaskGroup:
    """Tasks (indices) that should share one station."""

    def __init__(self, id: str, tasks: list[int]) -> None: ...
    id: str
    tasks: list[int]

class TaskPair:
    """Two tasks (indices) that must not share a station."""

    def __init__(self, first: int, second: int) -> None: ...
    first: int
    second: int

class AssemblyLineBalancingProblem:
    """The problem and its solution. Element access of `tasks` returns copies; write many stations with
    set_assignment.
    """

    def __init__(
        self,
        cycle_time: int,
        tasks: list[Task],
        precedences: list[Precedence] = ...,
        max_stations: int | None = None,
        same_station_groups: list[TaskGroup] = ...,
        different_station_pairs: list[TaskPair] = ...,
        warm_start: bool = False,
    ) -> None: ...
    cycle_time: int
    tasks: list[Task]
    precedences: list[Precedence]
    max_stations: int | None
    same_station_groups: list[TaskGroup]
    different_station_pairs: list[TaskPair]
    warm_start: bool
    """Start the next solve from the current stations; tasks at -1 are placed by the construction. False ignores
    them. Every solve resets it to False.
    """
    @property
    def score(self) -> Score: ...
    @property
    def station_count(self) -> int:
        """The stations of the last solve or scoring: max(task count, 1 + max station)."""
    def task_count(self) -> int: ...
    def station_loads(self) -> list[int]:
        """Processing time per station 0..max(station), empty middle stations included."""
    def stations_used(self) -> int:
        """Stations with a load > 0."""
    def assignment(self) -> list[int]:
        """The current station per task (-1 = unassigned)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write every task's station (each >= -1)."""

def calculate_score(problem: AssemblyLineBalancingProblem) -> Score:
    """The score at the default constraints, also stored in problem.score. Unassigned tasks cost nothing."""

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
        """Wall-clock budget (30 s). 0 returns the construction (or a complete warm start) unchanged."""
        unimproved_time_limit_seconds: float
        step_limit: int
        """0 = no step limit."""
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
        """Ruin and recreate as an ordinary move, judged by the acceptance rule; one such move costs ~ruinCount *
        station count score evaluations. 0 = off.
        """
        ruin_recreate_max_ruin: int
        descent_weight: float
        """Weight of the best-improvement descent. 0 = off."""

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        share: float
        """The share of the steps left by the built-in strategies that CloseStationMove and the small moves divide
        equally (1 = all of them).
        """
        close_station: bool
        """CloseStationMove: empty one used station in a single step."""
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

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        value_recommender_probability: float
        """The probability that a change move draws the new station from those the task's precedences and domain
        allow, instead of from all (0.5).
        """

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = auto: clamp(8 * task count, 400, 3200). The automatic length ends on a descent over the last tenth
        of the limit; one you set does not.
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
    """Construction, then late acceptance with ruin and recreate and CloseStationMove. Solves in place: sets
    task.station and problem.score and resets warm_start to False.
    """

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, problem: AssemblyLineBalancingProblem) -> None: ...
    def solve_with_constraints(
        self, problem: AssemblyLineBalancingProblem, constraints: Iterable[Any] | None = ...
    ) -> None:
        """The same solve, scored by the constraints given (see `optimaru.assembly_line_balancing.constraints`);
        None = the default set. A name may be picked several times, each pick with its own knobs, and the picks
        add up.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(
    problem: AssemblyLineBalancingProblem, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}.

    "costs" has one entry per station (0 .. station_count - 1), or one total for a global constraint.
    max_stations_cost and forbidden_task_stations_cost add "units", the stations they evaluate (ascending).

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.assembly_line_balancing.constraints.score()`
    turns it into a score.
    """

def recommend_placements(
    problem: AssemblyLineBalancingProblem, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a task id, best first: "value" (a station index), "score", "score_change" and
    "constraints". Read-only.
    """

def explain_placements(
    problem: AssemblyLineBalancingProblem, constraints: Iterable[Any] | None = None
) -> dict[str, Any]:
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
