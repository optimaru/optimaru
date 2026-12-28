"""Type stubs for `optimaru.sports_league_scheduling._core` — the sports-league-scheduling C++ solver.

The compiled module wraps the C++ domain in `optimaru/sports_league_scheduling/cpp`,
which imports the generic engine in `core/optimaru`.

Domain: assign a round (Round) to every match of the league (Match).
`Match.round` is the decision variable and holds a position in the
`LeagueSchedule.rounds` list (-1 == unassigned). Round adjacency (same day / next day /
first / last) is all based on `Round.index`.

Score convention: `hard` is the number of constraint violations (0 == feasible), `soft`
is minus the sum of travel distance (km) and classic penalties. Both are maximized.

Constraints (hard/soft), at the default
weights (the C++ components' defaults, reported by constraint_info()):
  hard 1. team_conflict_cost            -1 per pair of matches in the same round index
                                        sharing a team (once per pair even if both teams match)
  hard 2. consecutive_home_matches_cost when a team's home matches cover 4+ distinct consecutive
                                        round indices, -n for the run length
                                        (duplicate matches on one index count as 1)
  hard 3. consecutive_away_matches_cost the same for away matches
  hard 4. repeat_match_on_next_day_cost -1 per match whose return fixture is in the next round
                                        index (at most once per match)
  soft 5. start_to_away_hop_cost        per match with no previous round index,
                                        -dist(away, home)
  soft 6. home_to_away_hop_cost         for consecutive-index pairs (m1, m2) with m2.away ==
                                        m1.home, -dist(m1.home, m2.home)
  soft 7. away_to_away_hop_cost         if m2.away == m1.away,
                                        -dist(m1.home, m2.home)
  soft 8. away_to_home_hop_cost         if m2.home == m1.away,
                                        -dist(m1.home, m1.away)
  soft 9. away_to_end_hop_cost          per match with no next round index,
                                        -dist(home, away)
  soft 10. workday_classic_matches_cost per classic match in a non-weekend/holiday round
                                        -1000 (weight 1000)
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """Two-level score (hard, soft). `hard` is the integer violation sum (0 == feasible); `soft`
    is the objective. Lexicographic comparison (hard first)."""
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when hard >= 0: no hard constraint is violated."""

class Team:
    """Problem fact: a team. Matches reference teams by position in the team list."""
    def __init__(self, id: str, name: str = "") -> None: ...
    id: str
    name: str

class Round:
    """A round, the value a match is assigned. `index` is the round number the constraints use
    (>= 0; usually consecutive 0..N-1, but sparse is fine, however far apart)."""
    def __init__(self, index: int, weekend_or_holiday: bool = False) -> None: ...
    index: int
    weekend_or_holiday: bool

class Match:
    """One match to get a round. `round` is the decision
    variable (-1 == unassigned; the value is a position in the rounds list), written by the solver."""
    def __init__(
        self,
        id: str,
        home_team: int,
        away_team: int,
        classic_match: bool = False,
        round: int = -1,
    ) -> None: ...
    id: str
    home_team: int
    away_team: int
    classic_match: bool
    round: int

class LeagueSchedule:
    """The problem and its solution: teams/rounds (value range) + matches + the distance
    matrix. solve changes the matches' `round` and `score` in place.

    Note: list attributes such as `matches` return copies, so to change assignments use
    `set_assignment` or write them on the Matches before building the
    LeagueSchedule."""
    def __init__(
        self,
        teams: list[Team],
        rounds: list[Round],
        matches: list[Match],
        distance_to_team: list[list[int]] = ...,
    ) -> None: ...
    teams: list[Team]
    rounds: list[Round]
    matches: list[Match]
    distance_to_team: list[list[int]]
    """`[from][to]` km distance matrix (direction preserved). Empty list = all 0."""
    @property
    def score(self) -> Score: ...
    def team_count(self) -> int: ...
    def round_count(self) -> int: ...
    def match_count(self) -> int: ...
    def assignment(self) -> list[int]:
        """Current round value per match (the solution vector)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Bulk-write the round per match. ValueError if the length differs from the match count."""

def calculate_score(schedule: LeagueSchedule) -> Score:
    """Full recompute of all 10 constraints (also stored in `schedule.score`)."""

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
        """Wall-clock budget of solve() (default 30 s)."""
        unimproved_time_limit_seconds: float
        """Time limit since the last new best; 0 disables."""
        step_limit: int
        """Local-search step budget; 0 disables."""
        unimproved_step_limit: int
        """Step limit since the last new best; 0 disables."""
        target_score: tuple[int, float]
        """Stop early once bestScore >= (hard, soft). (0, -inf) stops at the first
        feasible."""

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
        """``config.custom_moves``: A step's move: this use case's own move, and your own in C++ (`libraries`)."""

        kempe_chain: bool
        """Enable KempeChainMove: two rounds trade a ring of matches that share teams, so that every
        team still plays once in both."""
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++: what `optimaru.moves.build` and `optimaru.moves.load`
        return. None by default. See docs/move-libraries.md."""
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1); the
        other moves share the rest as they would without a library."""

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

        nearby_size: int
        """Number of nearby neighbors — matches sharing a team, ordered by home ground distance.
        0 = automatic (4 * teams), negative disables nearby selection."""
        nearby_probability: float
        """Probability of drawing the swap partner from the nearby neighbors."""
        costliest_match_sample: int
        """Random sample size when picking a match to move — the one that carries the most of
        the soft constraints at their weights (the caller's constraints when given) is chosen
        (tournament selection). 1 means uniform random.
        While a hard constraint is violated it falls back to uniform random."""

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """LA history length. 0 = automatic (clamp(32 * matches, 400, 3200)). The first stage's length: the search restarts with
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
        """Number of independent multistarts (seed+i); the best wins."""
        full_assert: bool
        """Re-checks incremental == full recompute on every move (for debugging, slow)."""
        on_new_best: Callable[[int, Score], None] | None
        """Called on every new best: on_new_best(step, score)."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: LeagueSchedule) -> None:
        """Solves in place: writes matches[*].round and schedule.score."""

    def solve_with_constraints(self, schedule: LeagueSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.sports_league_scheduling.constraints). The given list replaces the default set; None
        keeps the default set. A name may be picked several times: each pick is its own
        instance with its own knobs, and the instances add up."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case: the
    three unit constraints first, then the globals): start_to_away_hop_cost,
    away_to_end_hop_cost, workday_classic_matches_cost, team_conflict_cost,
    consecutive_home_matches_cost, consecutive_away_matches_cost,
    repeat_match_on_next_day_cost, home_to_away_hop_cost, away_to_away_hop_cost,
    away_to_home_hop_cost. The same names optimaru.sports_league_scheduling.constraints uses."""

def constraint_costs(schedule: LeagueSchedule, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Per-constraint **raw** costs — before weight/exponent/offset/level rounding:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "medium" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}. The three unit constraints
    report one cost per round position, an empty round included, the seven globals
    a single total. None = the default constraints; a pick list (as for solve)
    scores exactly those picks, each entry carrying its pick's knobs, the k-th pick
    of a name keyed "<name>#<k>" from the second on.
    `optimaru.sports_league_scheduling.constraints.score()` takes these and produces a score. This is
    the only per-constraint surface."""

def recommend_placements(
    schedule: LeagueSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a match id, best first (optimaru._placements): "value" (a round
    index), "score", "score_change" and "constraints". Read-only."""

def explain_placements(schedule: LeagueSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
    """The constraint catalog, in list_constraints() order: start_to_away_hop_cost,
    away_to_end_hop_cost (soft, 1), workday_classic_matches_cost (soft, 1000),
    team_conflict_cost, consecutive_home_matches_cost, consecutive_away_matches_cost,
    repeat_match_on_next_day_cost (hard, 1), home_to_away_hop_cost,
    away_to_away_hop_cost, away_to_home_hop_cost (soft, 1); all flippable, none a
    reward, all scored by default (default_enabled).

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
