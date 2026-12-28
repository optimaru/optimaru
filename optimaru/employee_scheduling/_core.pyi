"""Type stubs of the employee-scheduling C++ solver.

Times are whole minutes from day 0, 00:00; the day of a time t is `t // MINUTES_PER_DAY`. The schedule object
holds the solution: each shift's `employee_index`, -1 = unassigned. `hard` counts the violations (0 = feasible),
`soft` is the objective; less negative is better for both.

``Solver(cfg).solve(schedule)`` uses the eight default constraints. For another cost function, pass picks to
`solve_with_constraints` or a `DecomposedCalculator` to `solve`. :func:`constraint_info` reports every
constraint's defaults.
"""

from collections.abc import Sequence
from typing import Any, Callable, Iterable, Literal, NamedTuple, Protocol, TypedDict, overload

from optimaru.moves import MoveLibrary

class ConstraintSpec(Protocol):
    """Anything with these attributes: the specs of optimaru.employee_scheduling.constraints and the JSON
    constraint models both have them. ``params()`` (optional) returns the domain parameters.
    """

    @property
    def name(self) -> str: ...
    @property
    def weight(self) -> float | None: ...
    @property
    def level(self) -> str | None: ...
    @property
    def exponent(self) -> float: ...

MINUTES_PER_DAY: int
"""Minutes in a day, 1440."""

MAX_DAY: int
"""The last day a shift or a day range may reach."""
CONSTRAINT_NAMES: tuple[str, ...]
"""Every name :meth:`DecomposedCalculator.add` accepts. Weight 1 each; "default" marks the eight of the default
set:

- ``"required_skill_cost"``: hard, default; assigned shifts whose skill the employee lacks
- ``"employee_unavailability_cost"``: hard, default; minutes on the employee's unavailable days
- ``"shift_overlap_cost"``: hard, default; minutes two shifts of one employee overlap
- ``"max_one_shift_per_day_cost"``: hard, default; pairs of shifts of one employee starting on one day
- ``"min_rest_cost"``: hard, default; minutes missing to ``min_gap_minutes`` (600) between two shifts
- ``"undesired_day_cost"``: soft, default; minutes on undesired days (``per_day``: 1 per shift)
- ``"desired_day_cost"``: soft reward, default; minutes on desired days (``per_day``: 1 per shift)
- ``"desired_shift_cost"``: soft reward; shifts that match a desired (day, location)
- ``"shift_count_imbalance_cost"``: soft, default, global; uneven shift counts
- ``"max_consecutive_days_cost"``: hard; days beyond ``value`` in a run of worked days
- ``"min_consecutive_days_cost"``: soft; days missing to ``value`` in a run
- ``"max_consecutive_days_off_cost"``: soft; days off beyond ``value`` between two worked days
- ``"rest_after_consecutive_work_cost"``: hard; days off missing to ``rest_days`` after ``work_days`` or more
  worked days in a row
- ``"max_weekly_minutes_cost"``: hard; minutes beyond ``minutes`` per calendar week (``week_anchor``)
- ``"min_weekly_minutes_cost"``: soft; minutes missing to ``minutes`` in every week (``week_anchor``)
- ``"min_weekly_rest_days_cost"``: hard; worked days beyond ``7 - value`` per calendar week
- ``"assignment_cost"``: soft; money: ``shift_costs[name][id]``, else ``cost_per_hour`` or ``cost_per_shift``
- ``"unassigned_shifts_cost"``: hard, global; shifts without an employee
- ``"shift_count_gap_cost"``: soft, global; busiest minus least busy shift count, beyond ``tolerance``
- ``"weekly_minutes_gap_cost"``: soft, global; the same for the minutes of each week, beyond
  ``tolerance_minutes``, in hours
- ``"shift_coverage_cost"``: soft, global; employees with ``worker_skill`` per (day, location) outside
  [``min_count``, ``max_count``]
- ``"location_run_length_cost"``: soft; runs of days at ``location`` outside [``min_run``, ``max_run``]
- ``"rest_after_location_run_cost"``: hard; worked days in the ``rest_days`` after a run at ``location``
- ``"location_run_gap_cost"``: soft; days missing to ``min_gap`` between two runs at ``location``
- ``"worker_location_count_cost"``: soft; shifts at ``location`` per holder of ``worker_skill`` outside
  [``min_count``, ``max_count``]
- ``"day_pattern_cost"``: soft; places where the days match ``pattern``, comma-separated locations, ``OFF``,
  ``*`` (any day), ``WORK`` or ``!x`` (worked, not at x)
- ``"target_days_off_cost"``: soft; days off missing to ``min_count`` among ``target_days``
- ``"worker_day_count_in_range_cost"``: soft; worked days in [``lo``, ``hi``] outside [``min_count``,
  ``max_count``]
- ``"location_imbalance_cost"``: soft, global; uneven counts over the holders of ``worker_skill``
- ``"worker_pairing_cost"``: soft, global; (day, location) pairs where ``anchor`` and ``paired`` are not
  together, or are

Unit constraints and ``shift_coverage_cost`` take a scope, ``worker_indices`` / ``shift_indices``; the other
global ones do not.
"""

def minutes(day: int, hour: int = 0, minute: int = 0) -> int:
    """Minutes from day 0, 00:00, the unit of `Shift.start` and `end`."""

class Score:
    """Hard and soft level, compared in that order. `hard` is a whole number, 0 = feasible; `soft` may be a
    fraction.
    """
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Employee:
    """A person with skills and wishes per day. The date sets hold day indices (see `minutes`)."""
    def __init__(
        self,
        name: str,
        skills: set[str] = ...,
        unavailable_dates: set[int] = ...,
        undesired_dates: set[int] = ...,
        desired_dates: set[int] = ...,
    ) -> None: ...
    name: str
    skills: set[str]
    unavailable_dates: set[int]
    undesired_dates: set[int]
    desired_dates: set[int]
    desired_shifts: set[tuple[int, str]]
    """Wished-for work as (day, location); see desired_shift_cost."""

class Shift:
    """A shift for one employee. `employee_index` is the decision (-1 = unassigned)."""
    def __init__(
        self,
        id: str,
        start: int,
        end: int,
        location: str = "",
        required_skill: str = "",
    ) -> None: ...
    id: str
    start: int
    """Minutes from day 0 (see `minutes`). Solving and scoring raise ValueError unless 0 <= start < end, with end
    at most 36525 days (about 100 years) from day 0.
    """
    end: int
    location: str
    required_skill: str
    """The skill the employee needs; "" = none. More than 64 different ones in a schedule raise ValueError when
    solving or scoring.
    """
    employee_index: int
    """An index into `EmployeeSchedule.employees`, -1 = unassigned. Solving and scoring raise ValueError for any
    other value.
    """
    pinned: bool
    """True: the shift keeps its employee, and must have one (ValueError when solving or scoring). The four
    constraints per shift (required skill, unavailability, undesired and desired day) skip it; those between
    shifts and the shift-count imbalance count it.
    """

class EmployeeSchedule:
    """The problem and its solution. A solve sets the shifts' `employee_index` and `score` in place. Solving and
    scoring raise ValueError for two shifts with one id or two employees with one name.
    """
    def __init__(self, employees: list[Employee], shifts: list[Shift]) -> None: ...
    employees: list[Employee]
    shifts: list[Shift]
    @property
    def score(self) -> Score: ...
    def assignment(self) -> list[int]:
        """The current employee index per shift."""

def calculate_score(schedule: EmployeeSchedule) -> Score:
    """The score at the eight default constraints, also stored in `schedule.score`. For others use
    :meth:`DecomposedCalculator.score`.
    """

class ConstraintTotalDict(TypedDict):
    name: str
    """The constraint's name, for example ``"day_pattern_cost"``."""
    label: str
    """Tells apart the instances of a constraint with parameters, for example ``"Day pattern[Location
    A,OFF,Location B]"``; "" without parameters.
    """
    cost: float
    """Weighted and shaped total; positive = penalty, negative = reward."""
    level: Literal["hard", "medium", "soft"]
    is_hard: bool

class DecomposedCalculator:
    """A cost function you assemble: pass it to ``Solver.solve(schedule, calc)`` or score a fixed assignment with
    it::

        DecomposedCalculator([RequiredSkillCost(), MinRestCost(weight=0.25, level="soft")])

    or add constraints by name with :meth:`add`. The same constraint may be added several times, each with its
    own parameters, scope and knobs, and the costs add up. :func:`default_calculator` has the eight defaults and
    scores like :func:`calculate_score`.
    """
    @overload
    def __init__(self) -> None: ...
    @overload
    def __init__(self, constraints: Iterable[ConstraintSpec]) -> None:
        """Each item needs `.name`, `.weight`, `.level` and `.exponent`; `.offset`, `.clip` and `params()` are
        optional. ValueError for an empty list (start with ``DecomposedCalculator()`` and ``add()`` instead), an
        unknown name, a reward on hard, a scope on a global constraint other than shift_coverage_cost, or an
        invalid knob value; TypeError for a knob of the wrong type.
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
        **params: object,
    ) -> None:
        """Add a constraint by name (see `CONSTRAINT_NAMES`). Every call adds its own instance.

        - ``weight``: a factor >= 0 on the cost; None = the default.
        - ``level``: "hard", "soft" or a ``Level``; None = the default. The rewards (desired_day_cost,
          desired_shift_cost) refuse "hard". There is no medium level here.
        - ``exponent``: shapes the cost per employee, ``weight * sign(c) * abs(c) ** exponent``. 2.0 = squared,
          so that many violations on one employee cost more.
        - ``offset``, ``clip`` (keywords): with ``clip=True`` (the default) only what lies beyond the offset
          counts, ``sign(c) * max(0, abs(c) - offset) ** exponent``. With ``clip=False`` the cost is ``(c -
          offset) ** exponent`` for every employee in the scope, a raw 0 included, and below the offset it is a
          reward. That is refused on hard, because hard 0 must mean no violation.
        - ``params``: the constraint's own options, such as ``value=6``, and the scope ``worker_indices`` /
          ``shift_indices``.

        ValueError for an unknown name, a refused level or an invalid value, TypeError for a knob of the wrong
        type or ``hard=``.
        """
    def score(self, schedule: EmployeeSchedule) -> Score:
        """Score the current assignment, also stored in `schedule.score`; :meth:`constraint_totals` then explains
        it.
        """
    def constraint_totals(self) -> list[ConstraintTotalDict]:
        """Weighted cost per constraint of the last scored or solved schedule."""
    @property
    def delta_group_count(self) -> int:
        """How many groups of constraints share one delta evaluation, as of the last score or solve."""

def default_calculator() -> DecomposedCalculator:
    """The eight default constraints at their default weights."""

def constraint_costs(
    schedule: EmployeeSchedule, constraints: Iterable[ConstraintSpec] | None = None
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level: {key: {"costs": [...], "weight":
    float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level": "hard" | "medium" |
    "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str, "default_weight": float,
    "default_level": str[, "units": [...]]}}.

    "costs" has one entry per employee, or one total for a global constraint. With a worker scope, "units" lists
    the employees it evaluates.

    None = the eight defaults; an empty list raises ValueError. With a pick list, each entry has its pick's
    knobs, and the k-th pick of a name, from the second on, has the key "<name>#<k>".
    `optimaru.employee_scheduling.constraints.score()` with the same list turns it into a score.
    """

def recommend_placements(
    schedule: EmployeeSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a shift id, best first: "value" (an employee name), "score", "score_change" and
    "constraints". Read-only.
    """

def explain_placements(schedule: EmployeeSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
    """The constraint catalog: the eight defaults (``default_enabled=True``, in ``get_constraints()`` order), then
    the others, unit constraints before global ones. The last row, disruption_cost, needs a reference plan and
    is not in list_constraints().
    """

class SolverConfig:
    """The solver settings, by stage of the solve. Read and write one as ``config.<group>.<name>``, or give whole
    groups when making it: ``SolverConfig(stop={"time_limit_seconds": 10})``. See `optimaru._config`.
    """

    def __init__(
        self,
        *,
        construction: dict[str, object] | None = None,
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

        employee_greedy: bool
        """Place unassigned shifts with a greedy construction that knows the days, before the search (default
        True).
        """
        greedy_repair_budget_fraction: float
        """The share of the time budget kept for a greedy repair of hard violations after the search, in [0, 0.9).
        Default 0.0 (off).
        """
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
        """Stop after this many seconds without a new best score; 0 = off."""
        step_limit: int
        """Maximum number of search steps; 0 = no limit."""
        unimproved_step_limit: int
        """Stop after this many steps without a new best score; 0 = off."""
        target_score: tuple[int, float]
        """Stop as soon as the best score reaches this (hard, soft). (0, -inf) = the first feasible solution.
        Default: never reached.
        """

    stop: Stop
    """When the search stops: the first limit reached."""

    class Perturbation:
        """``config.perturbation``: When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

        enabled: bool
        """Kick a stalled search with ruin and recreate."""
        unimproved_steps: int
        """Steps without a new best score before a kick, at least."""
        min_ruin_fraction: float
        """The smallest share of the shifts a kick ruins."""
        max_ruin_fraction: float
        """The largest share of the shifts a kick ruins."""
        max_ruin_count: int
        """The most shifts a kick ruins."""
        polish_steps: int
        """Steps of hill climbing with small moves after a kick."""

    perturbation: Perturbation
    """When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    class Strategies:
        """``config.strategies``: A step's move: built-in strategies, each with its weight as its share of steps."""

        ruin_recreate_weight: float
        """The probability that a step is a small ruin and recreate, judged by the acceptance rule. 0 = off (the
        default: tuned on the benchmark, descent does better here).
        """
        ruin_recreate_max_ruin: int
        """The most shifts such a move ruins, much fewer than a kick."""
        descent_weight: float
        """The probability that a step is a best-improvement descent over a pair of nearby shifts: every employee
        for each, and their swap, until nothing improves. One pass costs about 2 * employees evaluations
        (default 0.02).
        """
        descent_max_sweeps: int
        """The most passes over one pair (default 4)."""

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays with the small moves); and your own in C++ (`libraries`)."""

        guided: bool
        """Prefer shifts of employees with a hard violation, and employees who have the skill and are available
        (default True). False = uniform random moves.
        """
        smart_change: bool
        """Smart change move: try several employees for one shift and propose the best. Needs custom_moves.guided."""
        smart_change_candidate_count: int
        """Employees a smart change move tries (default 6)."""
        employee_day_repair: bool
        """Repair move: give one of two shifts on a day to an employee who is off. Needs custom_moves.guided."""
        employee_run_repair: bool
        """Repair move for runs of worked days that are too long. Needs custom_moves.guided."""
        employee_run_repair_max_days: int
        """The length of a run of worked days that triggers this repair (default 3)."""
        employee_window: bool
        """Window move: two employees swap all their shifts of a few days. Needs custom_moves.guided."""
        employee_window_max_days: int
        """The most days in such a window (default 3)."""
        employee_window_partners: int
        """Partners a window move tries (default 1). With more, it scores the swap with each and proposes the best;
        one evaluation per partner.
        """
        employee_window_eligible_partners: bool
        """Draw the partners only from employees who have the skill of the first shift and are available for it
        (default False). The other shifts of the window are not checked; the score counts their violations.
        """
        share: float
        """The share of the steps left by the built-in strategies that goes to the use case's own moves (default
        0.30). Each of them has an equal part, and one part stays with change and swap.
        """
        employee_unassign: bool
        """Unassign move (default False): leave a shift open, one from an overstaffed day and location or one of an
        employee with a hard violation. Useful only when an open shift costs less than a filled one, so put
        ``unassigned_shifts_cost`` on soft.
        """
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
        docs/move-libraries.md.
        """
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

    custom_moves: CustomMoves
    """A step's move: this use case's own moves, each with an equal part of their share of steps (one part stays
    with the small moves); and yours in C++ (`libraries`).
    """

    class Moves:
        """``config.moves``: A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

        change_weight: float
        """Relative weight of the change move; 0 = off."""
        swap_weight: float
        """Relative weight of the swap move; 0 = off."""
        relocate_weight: float
        """For ordered lists; unused here."""
        list_swap_weight: float
        """For ordered lists; unused here."""
        two_opt_weight: float
        """For ordered lists; unused here."""
        or_opt_weight: float
        """For ordered lists; unused here."""
        tail_swap_weight: float
        """For ordered lists; unused here."""

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        nearby_shifts: bool
        """Prefer shifts that start at about the same time as swap partners, descent pairs and in the related ruin
        (default True): that is where overlaps, double days and short rests arise. The size of the neighbor
        lists follows from the busiest 24 hours.
        """
        nearby_shifts_probability: float
        """How often a swap partner is drawn from the nearby shifts, in [0, 1] (default 0.65, tuned on the
        benchmark). 0.8 is better for 1000 shifts and more.
        """

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """Length of the late-acceptance history (default 400)."""

    acceptance: Acceptance
    """Whether the candidate becomes the current solution."""

    class RuinRecreate:
        """``config.ruin_recreate``: The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

        operator_decay: float
        """How slowly the operator weights adapt; higher = slower."""
        rewards: list[float]
        """Rewards for the outcomes new best, better, accepted and rejected."""
        employee_ruin: bool
        """Ruin the shifts of employees with violations. Needs custom_moves.guided and perturbation.enabled."""

    ruin_recreate: RuinRecreate
    """The ruin operators, their adaptive selection and the repair, shared by the kick and the strategies that ruin."""

    class Run:
        """``config.run``: Seeds, parallel starts and debugging aids."""

        random_seed: int
        """The same seed gives the same search. With several starts and a target, the start that reaches it first
        can differ between runs.
        """
        parallel_solver_count: int
        """Independent parallel starts (seed + i each); the best final score wins. A start that reaches
        `stop.target_score` stops the others. Ignored when `Solver.solve` gets a calculator.
        """
        full_assert: bool
        """Check every incremental score against a full recompute (debugging, much slower)."""
        on_new_best: Callable[[int, Score], None] | None
        """Called with (step, score) on every new best solution, on the solving thread. It takes the GIL, which
        solve() releases.
        """

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Late acceptance with guided moves and ruin and recreate. Solves in place: writes `shift.employee_index` and
    `schedule.score`.
    """
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(
        self,
        schedule: EmployeeSchedule,
        calculator: DecomposedCalculator = ...,
    ) -> None:
        """Without `calculator` the default constraints; with one, search and final score use its constraints, in
        one start.
        """
    def solve_with_constraints(self, schedule: EmployeeSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see optimaru.employee_scheduling.constraints), None =
        the default set. Each parallel start has a calculator of its own.
        """
