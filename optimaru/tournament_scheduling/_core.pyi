"""Type stubs for `optimaru.tournament_scheduling._core` — the tournament-scheduling C++ solver.

The compiled module wraps the C++ domain in `optimaru/tournament_scheduling/cpp`,
which imports the generic engine in `core/optimaru`.

Constraints (hard / medium / soft levels) and the score mapping
(registry names; default weights per raw unit, all 1):
  hard 1. team_conflict_cost                  -1 per pair of same-team assignments on one day
  hard 2. team_unavailability_cost            -1 when a (team, day) unavailability fact has an
                                              assignment
  med  3. assignment_count_imbalance_cost     LoadBalance unfairness of assignment counts per team
                                              (-1 medium per raw unit)
  soft 4. confrontation_count_imbalance_cost  LoadBalance unfairness of head-to-head counts per
                                              team pair

The engine score is Score(hard int, soft float), so medium is folded into
soft: ``soft = -(medium unfairness * MEDIUM_SCALE + soft unfairness)``
(MEDIUM_SCALE == 1e6; medium always dominates soft). "Unfairness" is
load-balance unfairness — sqrt(sum(load^2) - sum(load)^2 / n) rounded
to 6 significant digits (HALF_EVEN).
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

MEDIUM_SCALE: float

class Score:
    """Two-level score (hard, soft). `hard` is the integer violation sum (0 == feasible); `soft`
    is the folded medium/soft objective. Lexicographic comparison (hard first)."""
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when hard >= 0: no hard constraint is violated."""

class Team:
    """Problem fact: a participating team. Its list index is the value assigned to `TeamAssignment.team`.
    Results name a team by its `name`, so every team needs a name of its own."""
    def __init__(self, name: str) -> None: ...
    name: str

class Day:
    """Problem fact: a match day. Assignments/unavailability reference it by days index."""
    def __init__(self, date_index: int) -> None: ...
    date_index: int

class UnavailabilityPenalty:
    """Problem fact: (team, day) unavailable — one hard point of team_unavailability_cost
    when the cell has at least one assignment (one point per fact, however many assignments the cell holds)."""
    def __init__(self, team: int, day: int) -> None: ...
    team: int
    day: int

class TeamAssignment:
    """One match slot of a day. `team` is the decision variable
    (-1 == unassigned), written by the solver. ids must be unique."""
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
    """Index into the teams list; -1 == unassigned."""
    pinned: bool
    """If True, team is fixed (it counts in the score but never moves)."""

class TournamentSchedule:
    """The problem and its solution: teams (the values) + days + unavailability + assignments.
    solve changes the team_assignments' `team` and `score` in place.
    Results are read by team assignment id and name the team of each: solving and scoring
    raise ValueError for two team assignments with one id or two teams with one name.

    Note: list attributes such as `team_assignments` return copies, so use
    `set_assignment` to change assignments."""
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
        """Current team index per assignment (-1 == unassigned)."""

    def set_assignment(self, assignment: Sequence[int]) -> None:
        """Bulk-write the team of every assignment (length must equal the number of assignments)."""

def calculate_score(schedule: TournamentSchedule) -> Score:
    """Full recalculation (also stored in schedule.score)."""

def unfairness(loads: Sequence[int]) -> float:
    """Load-balance unfairness (6 significant digits, HALF_EVEN)."""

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
        """Stop early at or above this score. E.g. (0, -inf) == stop at the first feasible."""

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
        """Probability that a step runs a best-improvement descent over a nearby entity pair
        instead of the move mix (one sweep ≈ 2 * teams evaluations). Default 0 = off."""
        ruin_recreate_weight: float
        """Weight of destroy-repair as an ordinary move judged by the acceptor
        (separate from the stagnation kick). Default 0 = off."""
        ruin_recreate_max_ruin: int

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own move, on its weight's part of their share of steps (the rest stays with the small moves); and your own in C++ (`libraries`)."""

        share: float
        """Share of the steps the built-in strategies leave that may draw TeamCountMove. The move
        has a weight of 0.02 beside the small moves' 1, so at 1 it takes about one step in fifty."""
        team_count: bool
        """Macro moves on the number of loaded teams (empty / revive a team), with or without
        `constraints=`. The only path across the medium-level team-count barrier, so default True."""
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++: what `optimaru.moves.build` and `optimaru.moves.load`
        return. None by default. See docs/move-libraries.md."""
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1); the
        other moves share the rest as they would without a library."""

    custom_moves: CustomMoves
    """A step's move: this use case's own move, on its weight's part of their share of steps (the rest stays with the small moves); and your own in C++ (`libraries`)."""

    class Moves:
        """``config.moves``: A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

        change_weight: float
        swap_weight: float

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: nearby candidates and this use case's hints."""

        value_recommender: bool
        """Steers the value choice of change moves to hard-feasible teams (no match that day +
        not unavailable), with or without `constraints=`. Default False."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(8 * assignments, 400, 3200).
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
    def solve(self, schedule: TournamentSchedule) -> None:
        """Solves in place: writes team_assignments[*].team and schedule.score.
        Pinned assignments are kept."""

    def solve_with_constraints(self, schedule: TournamentSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.tournament_scheduling.constraints). The given list replaces the default set; None
        keeps the default set. A name may be picked several times: each pick is its own
        instance with its own knobs, its level included, and the instances add up. A pick
        on medium is folded into schedule.score.soft at MEDIUM_SCALE."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case:
    the two per-team constraints, then the two imbalance constraints).
    The same names optimaru.tournament_scheduling.constraints uses."""

def constraint_costs(
    schedule: TournamentSchedule, constraints: Iterable[Any] | None = ...
) -> dict[str, dict[str, Any]]:
    """Per-constraint, per-unit **raw** costs — before weight/exponent/offset/level rounding.
    A unit is a team; the two imbalance (global) constraints report one cost.
    `optimaru.tournament_scheduling.constraints.score()` takes these and produces a score:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str,
    "medium_fold": {"kind": "into_soft", "unit": 1e6}}}. The scoped
    team_unavailability_cost also carries "units": the teams with an unavailability
    fact, the only ones it evaluates (a literal offset, clip=False, charges those and
    no other team). None = the default constraints; a pick list (as for solve) scores
    exactly those picks, each entry carrying its pick's knobs, the k-th pick of a name
    keyed "<name>#<k>" from the second on. The medium fold belongs to the domain, so
    EVERY entry carries it."""

def recommend_placements(
    schedule: TournamentSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a team assignment id, best first (optimaru._placements): "value" (a
    team name), "score", "score_change" and "constraints". Read-only."""

def explain_placements(schedule: TournamentSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
    """The constraint catalog, in list_constraints() order: the default level and
    weight of each constraint (team_conflict_cost and team_unavailability_cost hard,
    assignment_count_imbalance_cost medium in medium units,
    confrontation_count_imbalance_cost soft; every default weight 1). All flippable,
    none a reward, all enabled by default.

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
