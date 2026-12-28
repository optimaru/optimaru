"""Type stubs for `optimaru.task_assigning._core` — the task-assigning C++ solver.

The compiled module wraps the C++ domain in `optimaru/task_assigning/cpp`,
which imports the generic engine in `core/optimaru`.

The decision variable is each `Employee.tasks` (sequence shape): the ordered list of task
indices the employee performs back to back. A task in no list is unassigned.
The derived values `Task.employee` (-1 == unassigned) / `Task.start_time` (-1 == unassigned)
are recomputed from the lists by `calculate_score` / `Solver.solve`.

Score convention (four score levels, [1]hard/[3]soft; all penalties),
at the default weights (constraint_info()):
  hard[0]  required_skill_cost                   required skills the employee lacks (hard, 1)
  soft[0]  unassigned_tasks_cost                 1 per unassigned task (medium, 1)
  soft[1]  squared_makespan_cost                 endTime^2 per employee, end of the last task (soft, 10**7)
  soft[2]  critical_priority_task_end_time_cost  endTime x 4 (soft, 4)
           major_priority_task_end_time_cost     endTime x 2 (soft, 2)
           minor_priority_task_end_time_cost     endTime x 1 (soft, 1)

Internally the engine uses Score(int64 hard, double soft). The medium level (soft0)
folds below hard and the soft level packs soft1 above soft2:
  engine.hard = hard * 10**9 + soft0     (medium_fold {"kind": "below_hard", "unit": 1e9})
  engine.soft = soft1 * 10**7 + soft2    (squared_makespan_cost's default weight 10**7)
(level priority holds while |soft0| < 10**9, |soft2| < 10**7, |soft1| < 9x10**8;
see cpp/ta/model/domain.hpp for the exact rules).
"""

from collections.abc import Callable, Iterable, Sequence
from enum import Enum
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """Four-level score, [1]hard/[3]soft. hard 0 == feasible (unassigned is soft0).
    Lexicographic comparison (hard > soft0 > soft1 > soft2)."""
    @property
    def hard(self) -> int: ...
    @property
    def soft0(self) -> int: ...
    @property
    def soft1(self) -> int: ...
    @property
    def soft2(self) -> int: ...
    def is_feasible(self) -> bool:
        """True when hard >= 0: no hard constraint is violated."""

class Affinity(Enum):
    """Employee-customer affinity. Duration multiplier: HIGH 1 / MEDIUM 2 / LOW 3 / NONE 4."""

    NONE = ...
    LOW = ...
    MEDIUM = ...
    HIGH = ...

class Priority(Enum):
    """endTime penalty weight: CRITICAL 4 / MAJOR 2 / MINOR 1 (soft[2])."""

    MINOR = ...
    MAJOR = ...
    CRITICAL = ...

class Customer:
    """Problem fact: a customer."""
    def __init__(self, id: str, name: str = "") -> None: ...
    id: str
    name: str

class TaskType:
    """Problem fact: a task type. base_duration is in minutes (before the affinity multiplier)."""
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
    """One task (the sequence element). task_type/customer are
    indices into the solution lists."""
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
        """Derived: index of the assigned employee (-1 == unassigned)."""
    @property
    def start_time(self) -> int:
        """Derived: start time (minutes; -1 == unassigned). The first task gets min_start_time,
        later ones max(previous end, min_start_time)."""

class Employee:
    """An employee. `tasks` is the decision variable (ordered
    task indices). Reading it from the solution returns a copy — bulk-write with
    TaskAssigningSolution.set_task_lists."""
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
    """The problem and its solution. The constructor validates index references and the integrity
    of the task lists (ranges, duplicate assignment), and that no two customers, no two tasks and
    no two employees share an id (results are read by id): ValueError otherwise."""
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
        """Task index list per employee (snapshot of the decision variable)."""
    def set_task_lists(self, task_lists: list[list[int]]) -> None:
        """Bulk-write the task lists per employee (validates length/range/duplicates)."""

def calculate_score(solution: TaskAssigningSolution) -> Score:
    """Full recompute of the four-level score at the default weights (recomputes the derived task fields +
    stores solution.score)."""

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
        target_score: tuple[int, int, int, int]
        """(hard, soft0, soft1, soft2): stop early once bestScore >= this. -(2**63)
        on soft1 or soft2 means no floor there (only hard and soft0 are compared),
        so (0, 0, -(2**63), -(2**63)) stops at the first solution with every skill
        met and every task assigned."""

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

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic, with the size of the problem.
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
        on_new_best: Callable[[int, Score], None] | None

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, solution: TaskAssigningSolution) -> None:
        """Solves in place: relocates employees[*].tasks and refreshes the derived task fields and
        solution.score."""

    def solve_with_constraints(self, solution: TaskAssigningSolution, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.task_assigning.constraints). The given list replaces the default set;
        None keeps the default set. A name may be picked several times: each pick is its
        own instance with its own knobs, its level included, and the instances add up.
        A pick moved onto medium lands on soft0 (below hard)."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case; the unit
    constraints first, the global unassigned_tasks_cost last): required_skill_cost,
    squared_makespan_cost, critical_priority_task_end_time_cost,
    major_priority_task_end_time_cost, minor_priority_task_end_time_cost,
    unassigned_tasks_cost. The same names optimaru.task_assigning.constraints uses."""

def constraint_costs(
    solution: TaskAssigningSolution, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw per-employee cost of every constraint (one total for the global
    unassigned_tasks_cost), before weight/exponent/offset/level:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str,
    "medium_fold": {"kind": "below_hard", "unit": 1e9}}}. Every employee is a unit the
    per-employee constraints evaluate, an idle one included (a literal offset,
    clip=False, charges it). None = the default constraints; a pick list (as for solve)
    scores exactly those picks, each entry carrying its pick's knobs, the k-th pick of a
    name keyed "<name>#<k>" from the second on. The medium fold is on EVERY entry: it
    belongs to the domain. `optimaru.task_assigning.constraints.score()` turns it into the
    engine score."""

def recommend_placements(
    solution: TaskAssigningSolution, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a task id, best first (optimaru._placements): "list" (an employee id)
    and "positions", "score", "score_change" and "constraints". Read-only. A task in no list is
    unassigned."""

def explain_placements(solution: TaskAssigningSolution, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
    """Per placed one, the score with the element taken out (to the unassigned pool where there is
    one), by constraint; per unplaced one, its best place and "blocked_by". Read-only. A task in no
    list is unassigned."""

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
    required_skill_cost (hard, 1), squared_makespan_cost (soft, 1e7),
    critical_priority_task_end_time_cost (soft, 4), major_priority_task_end_time_cost
    (soft, 2), minor_priority_task_end_time_cost (soft, 1), unassigned_tasks_cost
    (medium, 1); all flippable, none a reward, all scored by default (default_enabled).

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
