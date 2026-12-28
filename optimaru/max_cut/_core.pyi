"""Type stubs for `optimaru.max_cut._core` — the max-cut C++ solver.

The problem object holds the solution: each vertex's side (0 or 1; -1 =
unassigned, in no side) is the single assignment-shape decision variable, read and
written with `assignment()` / `set_assignment()`. A vertex with a fixed side
is pinned: the search never moves it.

Score (hard/soft, lexicographic), at the default weights: hard =
-(fixed vertices off their side + split same-side pairs + different-side pairs
left together + side-size shortfall/excess), soft = +(cut weight), a reward
(partition_imbalance_cost is an opt-in objective, weight 0). The weights are
the C++ components' defaults (constraint_info()); the problem carries none.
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
        """True when hard >= 0: no hard constraint is violated."""

class Edge:
    """Problem fact: an undirected weighted edge between two vertex indices. A
    self-loop is never cut; parallel edges add up."""

    def __init__(self, source: int, target: int, weight: int = 1) -> None: ...
    source: int
    target: int
    weight: int

class VertexPair:
    """Problem fact: two vertex indices that must share a side (same-side pairs)
    or sit on different sides (different-side pairs)."""

    def __init__(self, first: int, second: int) -> None: ...
    first: int
    second: int

class MaxCutProblem:
    """Problem and solution in one object. NOTE: list attributes return copies; assign whole lists
    and use set_assignment for the partition. Every entry point re-validates the
    facts (ValueError on an invalid one)."""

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
    """Per vertex: -1 = free, 0 / 1 = pinned to that side."""
    same_partition_pairs: list[VertexPair]
    different_partition_pairs: list[VertexPair]
    min_partition_size: int | None
    """None = 0."""
    max_partition_size: int | None
    """None = the vertex count. min == max (both given) = exact size: the search only swaps."""
    warm_start: bool
    """Start the next solve from the current partition (unassigned vertices take
    the default start); the solve resets it to False."""
    @property
    def score(self) -> Score: ...
    @property
    def scored(self) -> bool:
        """True once calculate_score or a solve has scored the partition."""
    def vertex_count(self) -> int: ...
    def cut_weight(self) -> int:
        """Weight of the edges with both endpoints assigned and on different sides."""
    def total_edge_weight(self) -> int: ...
    def side_size(self, side: int) -> int:
        """Vertices on `side` (0 or 1)."""
    def is_exact_size(self) -> bool:
        """min_partition_size == max_partition_size, both given."""
    def is_complete(self) -> bool:
        """Every vertex on side 0 or 1."""
    def assignment(self) -> list[int]:
        """The decision variable per vertex (0 / 1 / -1)."""
    def set_assignment(self, assignment: list[int]) -> None:
        """Bulk write of the decision variable (one entry per vertex, each -1, 0 or 1)."""

def calculate_score(problem: MaxCutProblem) -> Score:
    """Full recompute of the score at the default constraints (also stores
    problem.score and sets problem.scored). Raises ValueError on invalid facts. An
    unassigned vertex (-1) is in no side: it adds nothing to the cut, the sizes or
    the pair costs, except that a same-side pair whose FIRST vertex is assigned and
    whose second is not counts as split. (max_cut.calculate_score refuses a partial
    partition instead.)"""

class SolverConfig:
    """The solver settings, by stage of the solve: ``stop``, ``perturbation``, ``strategies``, ``custom_moves``, ``moves``, ``acceptance``, ``ruin_recreate``, ``run``.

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
        """Wall-clock budget (30 s by default). 0 returns the start partition unchanged."""
        unimproved_time_limit_seconds: float
        step_limit: int
        """0 = no step limit."""
        unimproved_step_limit: int
        target_score: tuple[int, float]
        """(hard, soft): stop early once bestScore >= this. (0, -inf) stops at
        the first feasible solution."""

    stop: Stop
    """When the search stops: the first limit reached."""

    class Perturbation:
        """``config.perturbation``: When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

        enabled: bool
        """Adaptive ruin-and-recreate kicks on stagnation (off in exact-size mode)."""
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
        """Destroy-and-repair as an ordinary acceptor-judged move (the engine's
        strategies.ruin_recreate_weight); 0 (default) = off; off in exact-size mode."""
        ruin_recreate_max_ruin: int
        descent_weight: float
        """Assignment-shape best-improvement descent strategy weight. 0 = off (off in exact-size mode)."""

    strategies: Strategies
    """A step's move: built-in strategies, each with its weight as its share of steps."""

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

        change_weight: float
        """A change move flips one vertex (0.8 by default; 0 in exact-size mode)."""
        swap_weight: float
        """A swap move exchanges a side-0 and a side-1 vertex (0.2 by default; 1 in
        exact-size mode)."""

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        late_acceptance_size: int
        """0 = auto: clamp(8 * vertex count, 400, 3200). The first stage's length: the search restarts with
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
        """Independent starts (seed + i each); the best wins."""
        full_assert: bool
        on_new_best: Callable[[int, Score], None] | None
        """Called as on_new_best(step, score) on every new best (by the first parallel start
        only). An exception it raises stops the solve and is raised by solve()."""

    run: Run
    """Seeds, parallel starts and debugging aids."""

class Solver:
    """Start partition + Late Acceptance local search (+ adaptive
    ruin-and-recreate). Solves IN PLACE: sets the partition, problem.score,
    scored = True and warm_start = False."""

    def __init__(self, config: SolverConfig = ...) -> None: ...
    def solve(self, problem: MaxCutProblem) -> None: ...
    def solve_with_constraints(self, problem: MaxCutProblem, constraints: Iterable[Any] | None = ...) -> None:
        """Score the same solve with a caller-chosen constraint set
        (see optimaru.max_cut.constraints). The given list replaces the default set; None
        keeps the default set. A name may be picked several times: each
        pick is its own instance with its own knobs (its level included), and the
        instances add up. There is no medium level: level="medium" raises ValueError."""

def list_constraints() -> list[str]:
    """Constraint names scored by this domain (default assembly order, snake_case):
    fixed_partition_cost, same_partition_pairs_cost, different_partition_pairs_cost,
    partition_size_bounds_cost, partition_imbalance_cost, cut_weight_cost. The same
    names optimaru.max_cut.constraints uses."""

def constraint_costs(problem: MaxCutProblem, constraints: Iterable[Any] | None = ...) -> dict[str, dict[str, Any]]:
    """Raw cost of every constraint, before weight/exponent/offset/level:
    {key: {"costs": [...], "weight": float, "exponent": float, "offset": float,
    "clip": bool, "global": bool, "level": "hard" | "soft",
    "reward": bool, "level_flippable": bool, "name": str, "label": str,
    "default_weight": float, "default_level": str}}, "level" being the level in
    effect (the pick's, or the default) and "hard" the same as level == "hard". The
    four unit constraints report [side 0, side 1]; partition_imbalance_cost and
    cut_weight_cost one total each ("global": True). None = the default constraints;
    a pick list (as for solve) scores exactly those picks, each entry carrying its
    pick's knobs, the k-th pick of a name keyed "<name>#<k>" from the second on.
    optimaru.max_cut.constraints.score() turns it into a score. Unassigned vertices follow
    the calculate_score rule."""

def recommend_placements(
    problem: MaxCutProblem, target: Any, top: int = 5, constraints: Iterable[Any] | None = None
) -> list[dict[str, Any]]:
    """The best `top` places for a vertex id, best first (optimaru._placements): "value" (a side (0
    or 1)), "score", "score_change" and "constraints". Read-only."""

def explain_placements(problem: MaxCutProblem, constraints: Iterable[Any] | None = None) -> dict[str, Any]:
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
    """The constraint catalog, in list_constraints() order: the four hard
    constraints at weight 1 (flippable), partition_imbalance_cost (soft, weight 0:
    opt-in, default_enabled False), then cut_weight_cost (soft, weight 1, a
    reward: level="hard" is refused and its level cannot change).

    The last row is disruption_cost (soft, 1, default_enabled False; not in list_constraints()),
    which a pick takes with a reference plan: DisruptionCost(reference=...)."""
