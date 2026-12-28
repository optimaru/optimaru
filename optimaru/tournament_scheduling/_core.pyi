"""Type stubs of the tournament-scheduling C++ solver.

The schedule object holds the solution: each team assignment's `team`, a team index (-1 = unassigned). The
engine's score has no medium level: ``soft = -(medium * MEDIUM_SCALE + raw soft)``, MEDIUM_SCALE = 1e6, which
keeps medium above soft.

Unfairness of loads is sqrt(sum(load^2) - sum(load)^2 / n), rounded to 6 significant digits (HALF_EVEN).
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

MEDIUM_SCALE: float

class Score:
    """Hard, then soft. `hard` is minus the violations (0 = feasible), `soft` holds medium and soft folded
    together.
    """
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Team:
    """A team. Its index in the list is the value of `TeamAssignment.team`. Results name a team by `name`, so names
    must be unique.
    """
    def __init__(self, name: str) -> None: ...
    name: str

class Day:
    """A match day. Assignments and penalties refer to it by index."""
    def __init__(self, date_index: int) -> None: ...
    date_index: int

class UnavailabilityPenalty:
    """The team cannot play on the day: one point of team_unavailability_cost when it has at least one slot there."""
    def __init__(self, team: int, day: int) -> None: ...
    team: int
    day: int

class TeamAssignment:
    """A match slot of a day. `team` is the decision. ids must be unique."""
    def __init__(
        self,
        id: int,
        day: int,
        index_in_day: int = 0,
        team: int = -1,
        pinned: bool = False,
    ) -> None: ...
    id: int
    day: int
    index_in_day: int
    team: int
    """A team index (-1 = unassigned)."""
    pinned: bool
    """True: the team is fixed. It counts in the score but never moves."""

class TournamentSchedule:
    """The problem and its solution. Element access of `team_assignments` returns copies; write teams with
    set_assignment. Solving and scoring raise ValueError for two assignments with one id or two teams with one
    name.
    """
    def __init__(
        self,
        teams: Sequence[Team],
        days: Sequence[Day],
        unavailability_penalties: Sequence[UnavailabilityPenalty] = (),
        team_assignments: Sequence[TeamAssignment] = (),
    ) -> None: ...
    teams: list[Team]
    days: list[Day]
    unavailability_penalties: list[UnavailabilityPenalty]
    team_assignments: list[TeamAssignment]
    @property
    def score(self) -> Score: ...
    def team_count(self) -> int: ...
    def day_count(self) -> int: ...
    def assignment(self) -> list[int]:
        """The current team index per assignment (-1 = unassigned)."""

    def set_assignment(self, assignment: Sequence[int]) -> None:
        """Write every assignment's team. The length must be the number of assignments."""

def calculate_score(schedule: TournamentSchedule) -> Score:
    """The score at the default constraints, also stored in schedule.score."""

def unfairness(loads: Sequence[int]) -> float:
    """Load-balance unfairness of the loads (6 significant digits, HALF_EVEN)."""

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
        """Stop as soon as the best score reaches this. (0, -inf) = the first feasible solution."""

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

        descent_weight: float
        """The probability that a step runs a best-improvement descent over a pair of nearby assignments (about 2 *
        teams evaluations) instead of a move. 0 = off.
        """
        ruin_recreate_weight: float
        """Weight of ruin and recreate as an ordinary move, judged by the acceptance rule (apart from the kick). 0
        = off.
        """
        ruin_recreate_max_ruin: int

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: a step's move: this use case's own move, on its weight's part of their share of
        steps (the rest stays with the small moves); and yours in C++ (`libraries`).
        """

        share: float
        """The share of the steps left by the built-in strategies that may draw TeamCountMove. Its weight is 0.02
        beside the small moves' 1, so at 1 it takes about one step in fifty.
        """
        team_count: bool
        """TeamCountMove: change the number of teams that play at all, in one step. Without it the search hardly
        ever gets from one number of teams to another.
        """
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
        docs/move-libraries.md.
        """
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

    custom_moves: CustomMoves
    """A step's move: this use case's own move, on its weight's part of their share of steps (the rest stays with
    the small moves); and yours in C++ (`libraries`).
    """

    class Moves:
        """``config.moves``: A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

        change_weight: float
        swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        value_recommender: bool
        """Draw the new team of a change move only from those that are available that day and not playing yet.
        Default False.
        """

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(8 * assignments, 400, 3200). The automatic length ends on a descent over the last
        tenth of the limit; one you set does not.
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
    def solve(self, schedule: TournamentSchedule) -> None:
        """Solves in place: sets team_assignments[*].team and schedule.score. Pinned assignments keep their team."""

    def solve_with_constraints(self, schedule: TournamentSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see optimaru.tournament_scheduling.constraints), None =
        the default set. The same constraint may be picked several times. Picks on medium are folded into
        schedule.score.soft at MEDIUM_SCALE.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(
    schedule: TournamentSchedule, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str, "medium_fold": {"kind": "into_soft", "unit": 1e6}}}.

    "costs" has one entry per team, or one total for the two imbalance constraints. team_unavailability_cost
    adds "units", the teams it evaluates (those with an unavailability fact). "medium_fold" is on every entry.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.tournament_scheduling.constraints.score()`
    turns it into a score.
    """

def recommend_placements(
    schedule: TournamentSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a team assignment id, best first: "value" (a team name), "score", "score_change"
    and "constraints". Read-only.
    """

def explain_placements(schedule: TournamentSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
