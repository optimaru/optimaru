"""Type stubs of the school-timetabling C++ solver, which has two domains:

- `canon`: the canonical domain with every constraint. The package re-exports it as its top level
  (`optimaru.school_timetabling.Timetable`, ...).
- the module's top level: the quickstart model (`optimaru.school_timetabling.quickstart`) and the constraint
  catalog of the canonical domain (`constraint_info`, `list_constraints`).

A quickstart lesson has one int variable for timeslot and room together::

    slot_room = timeslot_index * room_count + room_index   # -1 = unassigned

`hard` counts violations (0 = feasible), `soft` is the objective; higher is better for both. The quickstart
terms are fixed::

  hard  room_conflict_cost            -1 per pair of lessons in one timeslot and room
        teacher_conflict_cost         -1 per pair of a teacher's lessons in one timeslot
        class_conflict_cost           -1 per pair of a group's lessons in one timeslot
        teacher_unavailability_cost   -1 per lesson in a timeslot its teacher cannot take
  soft  teacher_room_change_cost      -1 per pair of a teacher's lessons in different rooms
        teacher_time_efficiency_cost  +1 per pair of a teacher's lessons in consecutive periods of a day
        class_subject_repeat_cost     -1 per pair of a group's lessons of one subject in consecutive periods of
        a day
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple, Protocol, TypedDict, overload

from optimaru.moves import MoveLibrary

class ConstraintInfo(NamedTuple):
    """One row of the constraint catalog."""

    name: str
    default_level: Literal["hard", "medium", "soft"]
    default_weight: float
    level_flippable: bool
    reward: bool
    default_enabled: bool

def constraint_info() -> list[ConstraintInfo]:
    """The constraint catalog of the canonical domain, in list_constraints() order. The last row, disruption_cost,
    is in no default set: it needs a reference plan.
    """

def list_constraints() -> list[str]:
    """The canonical constraint names, in catalog order (= canon.CONSTRAINT_NAMES)."""

class Score:
    """The score. `hard` is the sum of violations (0 = feasible), `soft` the objective. Hard is compared first."""
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Timeslot:
    """One (weekday, period) cell: day 0 = Monday, period from 1. Unique within a Timetable."""
    def __init__(self, day: int, period: int) -> None: ...
    day: int
    period: int

class Room:
    """A classroom or special room. `type` is information only."""
    def __init__(self, name: str, type: str = "") -> None: ...
    name: str
    type: str

class Lesson:
    """One lesson to place. `slot_room` is the decision."""
    def __init__(
        self,
        id: str,
        subject: str,
        teacher: str,
        student_group: str,
    ) -> None: ...
    id: str
    subject: str
    teacher: str
    student_group: str
    slot_room: int
    """timeslot_index * room_count + room_index; -1 = unassigned."""
    pinned: bool
    """True: `slot_room` is scored but never changes."""

class Timetable:
    """The timeslots, rooms and lessons. A solve writes the lessons' `slot_room` and `score` in place.

    `lessons` and the other lists return copies: change the assignment with `set_assignment`.
    """
    def __init__(
        self,
        timeslots: list[Timeslot],
        rooms: list[Room],
        lessons: list[Lesson],
        teacher_unavailable: dict[str, set[int]] = ...,
    ) -> None: ...
    timeslots: list[Timeslot]
    rooms: list[Room]
    lessons: list[Lesson]
    teacher_unavailable: dict[str, set[int]]
    """Teacher id -> the timeslot indices the teacher cannot take. A teacher left out is always available."""
    @property
    def score(self) -> Score: ...
    def timeslot_count(self) -> int: ...
    def room_count(self) -> int: ...
    def slot_room_count(self) -> int:
        """timeslot_count() * room_count(), the number of slot_room values."""
    def slot_room_of(self, timeslot_index: int, room_index: int) -> int: ...
    def timeslot_index_of(self, slot_room: int) -> int: ...
    def room_index_of(self, slot_room: int) -> int: ...
    def assignment(self) -> list[int]:
        """The current slot_room per lesson."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write every lesson's slot_room. ValueError when the length differs from the lesson count."""

def calculate_score(table: Timetable) -> Score:
    """Full recompute of the 7 terms, also stored in `table.score`."""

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
        """Wall-clock budget (30 s)."""
        unimproved_time_limit_seconds: float
        """Stop after this long without a new best; 0 = off."""
        step_limit: int
        """Steps of the local search; 0 = no limit."""
        unimproved_step_limit: int
        """Stop after this many steps without a new best; 0 = off."""
        target_score: tuple[int, float]
        """Stop once the best score reaches this (hard, soft). (0, -inf) stops at the first feasible solution.
        Default: unreachable.
        """

    stop: Stop
    """When the search stops: the first limit reached."""

    class Perturbation:
        """``config.perturbation``: When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

        enabled: bool
        """Ruin-and-recreate kicks when the search stalls."""
        unimproved_steps: int
        """The least steps without improvement before a kick."""
        min_ruin_fraction: float
        """The smallest share of the lessons one kick ruins."""
        max_ruin_fraction: float
        """The largest share of the lessons one kick ruins."""
        max_ruin_count: int
        """The most lessons one kick ruins."""
        polish_steps: int
        """Hill-climbing steps after each kick."""

    perturbation: Perturbation
    """When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    class Strategies:
        """``config.strategies``: A step's move: built-in strategies, each with its weight as its share of steps."""

        ruin_recreate_weight: float
        """Relative weight of ruin and recreate as an ordinary move, judged by the acceptance. One costs ruin count
        * slot_room_count evaluations. Negative (default) = 0.2 / slot_room_count when that count is in
        900..1300, else 0. 0 = off.
        """
        ruin_recreate_max_ruin: int
        """The most lessons one such move ruins (12)."""
        descent_weight: float
        """Relative weight of the best-improvement descent over nearby lesson pairs (0 = off)."""
        descent_max_sweeps: int
        """The most sweeps per descent (4)."""

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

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

        change_weight: float
        """Relative weight of the change move; 0 = off."""
        swap_weight: float
        """Relative weight of the swap move; 0 = off."""

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        same_group_nearby: bool
        """Lessons of the same student group are nearby: swap partners and lessons to ruin together. Default True."""
        same_group_nearby_probability: float
        """The probability of drawing the swap partner from the nearby list (0.5)."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """Length of the late-acceptance queue. 0 = clamp(8 * lesson count, 400, 3200)."""

    acceptance: Acceptance
    """Whether the candidate becomes the current solution."""

    class RuinRecreate:
        """``config.ruin_recreate``: The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

        operator_decay: float
        """How slowly the operator weights adapt; higher is slower."""
        rewards: list[float]
        """Rewards for the outcomes NEW_BEST, BETTER, ACCEPTED, REJECTED (exactly 4)."""

    ruin_recreate: RuinRecreate
    """The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

    class Run:
        """``config.run``: Seeds, parallel starts and debugging aids."""

        random_seed: int
        """0 = a random seed. Any other value is reproducible, except with several starts and a target score: which
        start reaches it first can differ.
        """
        parallel_solver_count: int
        """Independent parallel starts, start i with random_seed + i and the full budget; the best solution wins. A
        start that reaches `stop.target_score` stops the others. Default 1.
        """
        full_assert: bool
        """Check the incremental score against a full recompute after every move (debugging, very slow)."""
        on_new_best: Callable[[int, Score], None] | None
        """on_new_best(step, score), called on every new best solution. Takes the GIL, so it is safe from the
        threads of a multi-start.
        """

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Construction, then late acceptance with ruin and recreate. Solves in place: writes `lesson.slot_room` and
    `table.score`. Pinned lessons keep their assignment.
    """
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, table: Timetable) -> None: ...

class canon:
    """The canonical domain (`st::canon`): every constraint of the CP-SAT reference. At runtime the module
    `optimaru.school_timetabling._core.canon`, written as a class in this stub.

    At most 16 periods a day and weekday indices below 8; `prepare` rejects more.
    """

    class ObjectiveWeights:
        """Soft weights of a solve without constraints= (`config.cost.weights`), by constraint name; the defaults
        are those of `constraint_info()`. 0 drops the term. A value is a finite number >= 0: TypeError for a
        bool or a non-number, else ValueError.
        """
        def __init__(
            self,
            teacher_gap_cost: float = 20.0,
            teacher_workday_cost: float = 3.0,
            teacher_free_day_cost: float = 30.0,
            class_gap_cost: float = 10.0,
            avoided_period_cost: float = 5.0,
            non_preferred_period_cost: float = 1.0,
        ) -> None: ...
        teacher_gap_cost: float
        teacher_workday_cost: float
        teacher_free_day_cost: float
        class_gap_cost: float
        avoided_period_cost: float
        non_preferred_period_cost: float

    class Lesson:
        """One weekly period of a course or of a merged parallel group. `slot` is the decision: a timeslot index,
        -1 = unassigned.
        """
        def __init__(
            self,
            id: str,
            class_group_id: int,
            course_key: int,
            teachers: list[int],
            room_type_demand: list[int] = ...,
            block_group: int = -1,
            pinned: bool = False,
            slot: int = -1,
        ) -> None: ...
        id: str
        class_group_id: int
        course_key: int
        teachers: list[int]
        """Indices of every teacher of the lesson: two or more in team teaching, all sections' teachers in a merged
        lesson.
        """
        room_type_demand: list[int]
        """Rooms needed per special-room type. Empty = none."""
        allowed_slot: list[bool]
        """Per slot, whether the lesson may be there. Empty = everywhere."""
        preference_units: list[tuple[int, int]]
        """One (avoided mask, preferred mask) pair per member course, bit = period - 1. Empty: derived from the
        course_key masks.
        """
        block_group: int
        """Group of the lessons of one block (consecutive periods), -1 = none."""
        pinned: bool
        """True: the slot is fixed."""
        slot: int

    class Timetable:
        """Problem and solution in one object. Slot s is (day_of_slot[s], period_of_slot[s]). Days may have
        different numbers of periods: list only the cells that exist.
        """
        def __init__(
            self,
            day_of_slot: list[int],
            period_of_slot: list[int],
            lessons: list[canon.Lesson],
        ) -> None: ...
        day_of_slot: list[int]
        period_of_slot: list[int]
        lessons: list[canon.Lesson]
        teacher_count: int
        class_count: int
        room_capacity_by_type: list[int]
        """Number of rooms per special-room type."""
        teacher_max_per_day: list[int]
        teacher_max_per_week: list[int]
        """-1 = unlimited."""
        teacher_max_consecutive: list[int]
        teacher_preferred_free_days: list[int]
        """Per teacher, a mask of the weekdays requested free (bit 0 = Monday)."""
        course_daily_limit: list[int]
        course_avoided_period_mask: list[int]
        course_preferred_period_mask: list[int]
        teacher_ids: list[str]
        """The problem's teacher ids by teacher index (empty for a table built by hand)."""
        class_ids: list[str]
        """The problem's class group ids by class index (empty for a table built by hand)."""
        course_subject_ids: list[list[str]]
        """Per course_key, the subject id of each member course (empty for a table built by hand)."""
        course_ids: list[list[str]]
        """Per course_key, the id of each member course (empty for a table built by hand)."""
        @property
        def score(self) -> Score: ...
        @property
        def prepared(self) -> bool: ...
        def slot_count(self) -> int: ...
        def assignment(self) -> list[int]:
            """The current slot per lesson."""
        def set_assignment(self, assignment: list[int]) -> None:
            """Write every lesson's slot. ValueError when the length differs from the lesson count."""

    @overload
    @staticmethod
    def calculate_score(table: canon.Timetable) -> Score:
        """Full recompute at the default weights, also stored in `table.score`."""
    @overload
    @staticmethod
    def calculate_score(table: canon.Timetable, weights: canon.ObjectiveWeights) -> Score:
        """The same with the soft constraints at `weights`."""

    @staticmethod
    def prepare(table: canon.Timetable) -> None:
        """Check the table and build its derived lookups; ValueError on invalid input. Scoring and solving call it
        too.
        """

    @staticmethod
    def constraint_costs(
        table: canon.Timetable, constraints: Iterable[canon.ConstraintSpec] | None = None
    ) -> dict[str, dict[str, Any]]:
        """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order:
        {key: {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global":
        bool, "level": "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str,
        "label": str, "default_weight": float, "default_level": str}}.

        "costs" has one entry per slot, or one total for a global constraint. None = the default constraints.
        With a pick list, each entry has its pick's knobs, and the k-th pick of a name, from the second on, has
        the key "<name>#<k>". `optimaru.school_timetabling.constraints.score()` turns it into a score.
        """

    @staticmethod
    def recommend_placements(
        table: canon.Timetable, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
    ) -> list[dict[str, Any]]:
        """The best `top` places for a lesson id, best first: "value" (a (day, period) pair), "score",
        "score_change" and "constraints". Read-only.
        """

    @staticmethod
    def explain_placements(table: canon.Timetable, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
        """For each placed one, the score at its best other value ("alternative"), by constraint. For each unplaced
        one, its best place and "blocked_by". Read-only.
        """

    class ConstraintSpec(Protocol):
        """What a constraint pick must have; the specs of `optimaru.school_timetabling.constraints` do. None as
        `weight` or `level` is the constraint's default. `level` is "hard", "soft" or a `Level` (no medium
        here); `offset` and `clip` are optional (0.0 / True).
        """

        @property
        def name(self) -> str: ...
        @property
        def weight(self) -> float | None: ...
        @property
        def level(self) -> str | None: ...
        @property
        def exponent(self) -> float: ...

    CONSTRAINT_NAMES: tuple[str, ...]
    """Every name a selection accepts, in catalog order. `constraint_info()` reports the default levels and
    weights.
    """

    UNASSIGNED_LESSONS_SOFT_WEIGHT: float
    """The recommended weight of a soft unassigned_lessons_cost (partial timetabling): 10000 per unplaced period."""

    class ConstraintTotalDict(TypedDict):
        name: str
        label: str
        cost: float
        """The weighted total; positive = penalty."""
        level: Literal["hard", "medium", "soft"]
        is_hard: bool

    class DecomposedCalculator:
        """A cost function assembled from constraints, for ``Solver.solve(table, calc)`` or to score a fixed
        assignment. The default set (:func:`default_calculator`) gives the same score as
        :func:`calculate_score`.
        """

        @overload
        def __init__(self) -> None: ...
        @overload
        def __init__(self, constraints: Iterable[canon.ConstraintSpec] | None) -> None:
            """From constraint picks, which replace the defaults; None = the default set. Several picks of one name
            add up. An empty list raises ValueError, a wrong knob type TypeError.
            """

        def add(
            self,
            name: str,
            weight: float | None = None,
            level: str | None = None,
            exponent: float = 1.0,
            *,
            offset: float = 0.0,
            clip: bool = True,
        ) -> None:
            """Add one constraint by name (`CONSTRAINT_NAMES`); a name added twice counts twice.

            ``weight`` and ``level`` None keep the constraint's defaults; fixed_slots_cost and
            parallel_groups_cost refuse "soft". The contribution of a cost c is ``weight * sign(c) * max(0, |c|
            - offset)^exponent``, or with ``clip=False`` ``weight * (c - offset)^exponent`` (sign kept, every
            slot charged). Raises ValueError for an unknown name, and for ``clip=False`` with an offset on hard:
            hard 0 must mean no violation.
            """

        def score(self, table: canon.Timetable) -> Score:
            """Score `table` with this assembly, also stored in `table.score`. :meth:`constraint_totals` then
            explains it.
            """

        def constraint_totals(self) -> list[canon.ConstraintTotalDict]:
            """The weighted cost per constraint of the last score or solve, in list_constraints() order."""

        def constraint_costs(self, table: canon.Timetable) -> dict[str, dict[str, Any]]:
            """The raw costs of this assembly's constraints on `table`, in the shape of `canon.constraint_costs`.
            Resets the calculator to `table`.
            """

        @property
        def delta_group_count(self) -> int:
            """The number of delta groups the last reset or solve compiled."""

    @staticmethod
    def default_calculator() -> canon.DecomposedCalculator:
        """A calculator with the default set, which scores like `calculate_score`."""

    class SolverConfig:
        """The solver settings, by stage of the solve. Read and write one as ``config.<group>.<name>``, or give
        whole groups when making it: ``SolverConfig(stop={"time_limit_seconds": 10})``. See `optimaru._config`.
        """

        def __init__(
            self,
            *,
            stop: dict[str, object] | None = None,
            cost: dict[str, object] | None = None,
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

        class Stop:
            """``config.stop``: When the search stops: the first limit reached."""

            time_limit_seconds: float
            unimproved_time_limit_seconds: float
            step_limit: int
            unimproved_step_limit: int
            target_score: tuple[int, float]

        stop: Stop
        """When the search stops: the first limit reached."""

        class Cost:
            """``config.cost``: What a solution is scored on, beyond the constraints passed to solve()."""

            weights: canon.ObjectiveWeights
            """The soft weights of a solve without constraints. A calculator's constraints have their own."""

        cost: Cost
        """What a solution is scored on, beyond the constraints passed to solve()."""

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
            """Relative weight of ruin and recreate as an ordinary move. 0 (default) or negative = off."""
            ruin_recreate_max_ruin: int
            descent_weight: float
            descent_max_sweeps: int

        strategies: Strategies
        """A step's move: built-in strategies, each with its weight as its share of steps."""

        class CustomMoves:
            """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

            smart_class_swap: bool
            """SmartClassSwapMove: the best of k swaps of a lesson with others of its class. While a hard
            constraint is violated, one plain move of a violating lesson instead.
            """
            smart_class_swap_candidates: int
            kempe_chain: bool
            """KempeChainMove: two slots trade a chain of lessons that share a class or a teacher, so that nobody
            is in two places.
            """
            reassign_candidates: int
            """Slots tried when an unassigned lesson is put back (32). Used only when unassigned_lessons_cost is
            soft or left out. A tight timetable has few slots without a clash, so it looks at more than the swap
            does.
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

        class Selection:
            """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

            hot_lesson_probability: float
            """The probability that a move picks a lesson with a hard violation (0 = off)."""
            same_class_nearby: bool
            """Lessons of the same class are nearby: swap partners and lessons to ruin together."""
            same_class_nearby_probability: float

        selection: Selection
        """What a small move moves: nearby candidates and this use case's hints."""

        class Acceptance:
            """``config.acceptance``: Whether the candidate becomes the current solution."""

            late_acceptance_size: int
            """0 = clamp(4 * lesson count, 400, 3200)."""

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
        """Construction, then late acceptance with ruin and recreate; new slots are drawn from the allowed ones.
        Solves in place.
        """
        def __init__(self, config: canon.SolverConfig = ...) -> None: ...
        @overload
        def solve(self, table: canon.Timetable) -> None:
            """Solve on the default constraints, the soft ones at `config.cost.weights`."""
        @overload
        def solve(self, table: canon.Timetable, calculator: canon.DecomposedCalculator) -> None:
            """Solve on the constraints of `calculator`; `config.cost.weights` is ignored. One start only:
            parallel_solver_count is ignored.

            Lessons can end unassigned only when `unassigned_lessons_cost` is soft or left out.
            """
        def solve_with_constraints(self, table: canon.Timetable, constraints: Iterable[Any] | None = ...) -> None:
            """The same on constraint picks (see optimaru.school_timetabling.constraints); None = the default set
            at its default weights. Each parallel start builds its own calculator.
            """
