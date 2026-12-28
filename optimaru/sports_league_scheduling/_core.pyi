"""Type stubs of the sports-league-scheduling C++ solver.

The decision is `Match.round`, a position in `LeagueSchedule.rounds` (-1 = unassigned). The constraints compare
rounds by `Round.index`: the same index, the next one, or none before or after.

`hard` is 0 when the schedule is feasible, `soft` is minus the km traveled and the classic-match penalties;
closer to 0 is better.
"""

from collections.abc import Callable, Iterable, Sequence
from typing import Any, Literal, NamedTuple

from optimaru.moves import MoveLibrary

class Score:
    """The score. `hard` is the sum of violations (0 = feasible), `soft` the objective. Hard is compared first."""
    @property
    def hard(self) -> int: ...
    @property
    def soft(self) -> float: ...
    def is_feasible(self) -> bool:
        """True when no hard constraint is violated (hard >= 0)."""

class Team:
    """A team. Matches name teams by their position in the team list."""
    def __init__(self, id: str, name: str = "") -> None: ...
    id: str
    name: str

class Round:
    """A round. `index` is its number for the constraints (>= 0), usually 0..N-1; gaps of any width are allowed and
    separate the rounds around them.
    """
    def __init__(self, index: int, weekend_or_holiday: bool = False) -> None: ...
    index: int
    weekend_or_holiday: bool

class Match:
    """A match. `round` is the decision: a position in the rounds list (-1 = unassigned)."""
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
    """The problem and its solution: teams, rounds, matches and distances. A solve changes the matches' `round` and
    `score`.

    `matches` and the other lists return copies: write the rounds with `set_assignment`, or on the matches
    before building the schedule.
    """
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
    """`[from][to]` in km; the two directions may differ. An empty list = all 0."""
    @property
    def score(self) -> Score: ...
    def team_count(self) -> int: ...
    def round_count(self) -> int: ...
    def match_count(self) -> int: ...
    def assignment(self) -> list[int]:
        """The current round per match (-1 = unassigned)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write the round of every match. ValueError if the length is not the match count."""

def calculate_score(schedule: LeagueSchedule) -> Score:
    """The score at the default constraints, also stored in `schedule.score`."""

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
        """Wall-clock budget (30 s)."""
        unimproved_time_limit_seconds: float
        """Stop after this long without a new best; 0 = off."""
        step_limit: int
        """Stop after this many steps; 0 = off."""
        unimproved_step_limit: int
        """Stop after this many steps without a new best; 0 = off."""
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

    class CustomMoves:
        """``config.custom_moves``: A step's move: this use case's own move, and your own in C++ (`libraries`)."""

        kempe_chain: bool
        """KempeChainMove: two rounds trade a ring of matches that share teams, so every team still plays once in
        both.
        """
        libraries: Sequence[MoveLibrary]
        """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
        docs/move-libraries.md.
        """
        library_share: float
        """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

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
        """How many near matches each match keeps: those that share a team, closest home grounds first. 0 =
        automatic (4 * teams), negative = off.
        """
        nearby_probability: float
        """The probability that a swap takes its partner from the near matches."""
        costliest_match_sample: int
        """A move takes the costliest of this many random matches, by its part of the soft constraints at their
        weights. 1 = any match. While a hard constraint is violated, any match is taken.
        """

    selection: Selection
    """What a small move moves: nearby candidates and this use case's hints."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = automatic: clamp(32 * matches, 400, 3200). A stalled search restarts with twice the history while
        the next stage fits in the budget, unless the solve starts from a given solution. The automatic length
        ends on a descent over the last tenth of the limit; one you set does not.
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
        """Independent starts, one thread each (seed + i); the best one wins."""
        full_assert: bool
        """Check every incremental score against a full recompute (debugging, slow)."""
        on_new_best: Callable[[int, Score], None] | None
        """Called on every new best solution with (step, score)."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, schedule: LeagueSchedule) -> None:
        """Solves in place: writes matches[*].round and schedule.score."""

    def solve_with_constraints(self, schedule: LeagueSchedule, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given instead of the default set; None = the defaults. A name
        may be picked several times, each pick with its own knobs, and the picks add up.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(schedule: LeagueSchedule, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "medium" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}.

    "costs" has one entry per round position, empty rounds included, for start_to_away_hop_cost,
    away_to_end_hop_cost and workday_classic_matches_cost, and one total for the others.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.sports_league_scheduling.constraints.score()`
    turns it into a score.
    """

def recommend_placements(
    schedule: LeagueSchedule, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a match id, best first: "value" (a round index), "score", "score_change" and
    "constraints". Read-only.
    """

def explain_placements(schedule: LeagueSchedule, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
