"""Type stubs of the max-cut C++ solver.

The problem object holds the solution: each vertex's side (0 or 1; -1 = unassigned), read with `assignment()`
and written with `set_assignment()`. The search never moves a vertex with a fixed side.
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

class Edge:
    """An undirected weighted edge between two vertex indices. A self-loop is never cut; parallel edges add up."""

    def __init__(self, source: int, target: int, weight: int = 1) -> None: ...
    source: int
    target: int
    weight: int

class VertexPair:
    """Two vertex indices that must be on the same side, or on different sides."""

    def __init__(self, first: int, second: int) -> None: ...
    first: int
    second: int

class MaxCutProblem:
    """The problem and its solution. List attributes return copies: assign whole lists, and write sides with
    set_assignment. Every call checks the problem again (ValueError).
    """

    def __init__(
        self,
        vertex_ids: list[str],
        edges: list[Edge] = ...,
        fixed_side: list[int] | None = None,
        same_partition_pairs: list[VertexPair] = ...,
        different_partition_pairs: list[VertexPair] = ...,
        min_partition_size: int | None = None,
        max_partition_size: int | None = None,
        side: list[int] | None = None,
        warm_start: bool = False,
    ) -> None:
        """`fixed_side` / `side`: one entry per vertex, each -1, 0 or 1 (None = all -1)."""
    vertex_ids: list[str]
    edges: list[Edge]
    fixed_side: list[int]
    """Per vertex: -1 = free, 0 / 1 = fixed to that side."""
    same_partition_pairs: list[VertexPair]
    different_partition_pairs: list[VertexPair]
    min_partition_size: int | None
    """None = 0."""
    max_partition_size: int | None
    """None = the vertex count. Equal to min_partition_size (both given) = exact size: the search only swaps."""
    warm_start: bool
    """Start the next solve from the current partition; vertices without a side take the default start. Every solve
    resets it to False.
    """
    @property
    def score(self) -> Score: ...
    @property
    def scored(self) -> bool:
        """True once calculate_score or a solve has scored the partition."""
    def vertex_count(self) -> int: ...
    def cut_weight(self) -> int:
        """Weight of the edges between the two sides."""
    def total_edge_weight(self) -> int: ...
    def side_size(self, side: int) -> int:
        """The number of vertices on `side` (0 or 1)."""
    def is_exact_size(self) -> bool:
        """Both bounds given and equal."""
    def is_complete(self) -> bool:
        """Every vertex on side 0 or 1."""
    def assignment(self) -> list[int]:
        """The current side per vertex (0, 1 or -1)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Write every vertex's side (-1, 0 or 1)."""

def calculate_score(problem: MaxCutProblem) -> Score:
    """The score at the default constraints, also stored in problem.score; sets problem.scored. Raises ValueError
    on an invalid problem.

    An unassigned vertex (-1) adds nothing to any cost, except that a same-side pair whose first vertex is
    assigned and whose second is not counts as split. (`max_cut.calculate_score` refuses a partial partition.)
    """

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
        """Wall-clock budget (30 s). 0 returns the start partition unchanged."""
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
        """Ruin-and-recreate kicks when the search stalls (off with exact size bounds)."""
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
        """Ruin and recreate as an ordinary move, judged by the acceptance rule. 0 (default) = off; off with exact
        size bounds.
        """
        ruin_recreate_max_ruin: int
        descent_weight: float
        """Weight of the best-improvement descent. 0 = off; off with exact size bounds."""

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
        """A change flips one vertex (0.8; 0 with exact size bounds)."""
        swap_weight: float
        """A swap exchanges a vertex of side 0 and one of side 1 (0.2; 1 with exact size bounds)."""

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = auto: clamp(8 * vertex count, 400, 3200), ending on a descent over the last tenth of the limit (a
        length you set does not). A stalled search restarts with twice the length while the next stage fits in
        the budget, unless the solve starts from a given solution.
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
        """Independent starts (seed + i each); the best wins."""
        full_assert: bool
        on_new_best: Callable[[int, Score], None] | None
        """Called as on_new_best(step, score) on every new best, by the first parallel start only. An exception it
        raises stops the solve and comes out of solve().
        """

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Start partition, then late acceptance with ruin and recreate. Solves in place: sets the partition,
    problem.score and scored, and resets warm_start to False.
    """

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, problem: MaxCutProblem) -> None: ...
    def solve_with_constraints(self, problem: MaxCutProblem, constraints: Iterable[Any] | None = ...) -> None:
        """The same solve, scored by the constraints given (see optimaru.max_cut.constraints), None = the defaults.
        There is no medium level: level="medium" raises ValueError.
        """

def list_constraints() -> list[str]:
    """The constraint names, in catalog order."""

def constraint_costs(problem: MaxCutProblem, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight, exponent, offset and level, in list_constraints() order: {key:
    {"costs": [...], "weight": float, "exponent": float, "offset": float, "clip": bool, "global": bool, "level":
    "hard" | "soft", "reward": bool, "level_flippable": bool, "name": str, "label": str, "default_weight":
    float, "default_level": str}}.

    "costs" has one entry per side ([side 0, side 1]), or one total for partition_imbalance_cost and
    cut_weight_cost. Unassigned vertices count as in calculate_score.

    None = the default constraints. With a pick list, each entry has its pick's knobs, and the k-th pick of a
    name, from the second on, has the key "<name>#<k>". `optimaru.max_cut.constraints.score()` turns it into a
    score.
    """

def recommend_placements(
    problem: MaxCutProblem, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a vertex id, best first: "value" (a side, 0 or 1), "score", "score_change" and
    "constraints". Read-only.
    """

def explain_placements(problem: MaxCutProblem, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
