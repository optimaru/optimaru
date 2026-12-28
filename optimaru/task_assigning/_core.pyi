"""Type stubs of the task-assigning C++ solver.

The solution object holds each employee's `tasks`: an ordered list of task indices, done back to back. A task in
no list is unassigned. `Task.employee` and `Task.start_time` are derived from the lists by `calculate_score` and
`Solver.solve`.

The score has four levels (hard, soft0, soft1, soft2), the engine's own two:

    engine.hard = hard * 10**9 + soft0
    engine.soft = soft1 * 10**7 + soft2

This keeps the order of the levels while |soft0| < 10**9, |soft1| < 9 * 10**8 and |soft2| < 10**7.
"""

from collections.abc import Callable, Iterable, Sequence
from enum import Enum
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """Hard and three soft levels, compared in that order. hard 0 = every skill is met; soft0 counts the unassigned
    tasks.
    """
    @property
    def hard(self) -> int: ...
    @property
    def soft0(self) -> int: ...
    @property
    def soft1(self) -> int: ...
    @property
    def soft2(self) -> int: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Affinity(Enum):
    """Affinity of an employee for a customer. It multiplies the duration: HIGH 1, MEDIUM 2, LOW 3, NONE 4."""

    NONE = ...
    LOW = ...
    MEDIUM = ...
    HIGH = ...

class Priority(Enum):
    """Weight of a task's end time on soft2: CRITICAL 4, MAJOR 2, MINOR 1."""

    MINOR = ...
    MAJOR = ...
    CRITICAL = ...

class Customer:
    """A customer."""
    def __init__(self, id: str, name: str = "") -> None: ...
    id: str
    name: str

class TaskType:
    """A task type. base_duration is in minutes, before the affinity multiplier."""
    def __init__(
        self,
        code: str,
        title: str = "",
        base_duration: int = 0,
        required_skills: list[str] = ...,
    ) -> None: ...
    code: str
    title: str
    base_duration: int
    required_skills: list[str]

class Task:
    """A task. task_type and customer are indices into the solution's lists."""
    def __init__(
        self,
        id: str,
        task_type: int,
        index_in_task_type: int = 0,
        customer: int = -1,
        min_start_time: int = 0,
        priority: Priority = ...,
    ) -> None: ...
    id: str
    task_type: int
    index_in_task_type: int
    customer: int
    min_start_time: int
    priority: Priority
    @property
    def employee(self) -> int:
        """Derived: the employee's index (-1 = unassigned)."""
    @property
    def start_time(self) -> int:
        """Derived: the start in minutes (-1 = unassigned): min_start_time for the first task of a list, then
        max(end of the previous task, min_start_time).
        """

class Employee:
    """An employee. `tasks` is the decision: ordered task indices. An employee read from the solution is a copy;
    write with TaskAssigningSolution.set_task_lists.
    """
    def __init__(
        self,
        id: str,
        full_name: str = "",
        skills: list[str] = ...,
        affinity_by_customer: list[Affinity] = ...,
        tasks: list[int] = ...,
    ) -> None: ...
    id: str
    full_name: str
    skills: list[str]
    affinity_by_customer: list[Affinity]
    tasks: list[int]

class TaskAssigningSolution:
    """The problem and its solution. The constructor raises ValueError for an index out of range, a task assigned
    twice, and two customers, tasks or employees with one id.
    """
    def __init__(
        self,
        task_types: list[TaskType],
        customers: list[Customer],
        tasks: list[Task],
        employees: list[Employee],
    ) -> None: ...
    @property
    def task_types(self) -> list[TaskType]: ...
    @property
    def customers(self) -> list[Customer]: ...
    @property
    def tasks(self) -> list[Task]: ...
    @property
    def employees(self) -> list[Employee]: ...
    @property
    def score(self) -> Score: ...
    def task_lists(self) -> list[list[int]]:
        """The current task indices per employee."""
    def set_task_lists(self, task_lists: list[list[int]]) -> None:
        """Write every employee's task list. ValueError for a wrong length, an index out of range or a task
        assigned twice.
        """

def calculate_score(solution: TaskAssigningSolution) -> Score:
    """The score at the default constraints, also stored in solution.score. Sets the derived task fields."""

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
        target_score: tuple[int, int, int, int]
        """(hard, soft0, soft1, soft2): stop as soon as the best score reaches this. -(2**63) on soft1 or soft2
        means no floor there, so (0, 0, -(2**63), -(2**63)) stops once every skill is met and every task
        assigned.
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

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(8 * tasks, 400, 3200). The automatic length ends on a descent over the last tenth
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
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, solution: TaskAssigningSolution) -> None:
        """Solves in place: sets employees[*].tasks, the derived task fields and solution.score."""

    def solve_with_constraints(self, solution: TaskAssigningSolution, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see optimaru.task_assigning.constraints), None = the
        default set. The same constraint may be picked several times. A pick on medium counts in soft0.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order: the unit constraints, then the global unassigned_tasks_cost."""

def constraint_costs(
    solution: TaskAssigningSolution, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "medium_fold": {"kind": "below_hard", "unit": 1e9}}}.

    "costs" has one entry per employee, idle ones included, or one total for the global unassigned_tasks_cost.
    "medium_fold" is on every entry.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.task_assigning.constraints.score()` turns it
    into a score.
    """

def recommend_placements(
    solution: TaskAssigningSolution, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a task id, best first: "list" (an employee id), "positions", "score",
    "score_change" and "constraints". Read-only.
    """

def explain_placements(solution: TaskAssigningSolution, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """For each assigned task, the score without it, by constraint. For each unassigned one, its best place and
    "blocked_by". Read-only.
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
