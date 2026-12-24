"""The generic modeling layer's bridge to the optimaru engine (see `optimaru.modeling`).

Not for direct use: `optimaru.modeling` checks a model and calls these with its
description (a dict). Only `SolverConfig` and `AcceptorType` are re-exported there.
"""

from collections.abc import Callable, Sequence
from enum import Enum
from typing import Any

from optimaru.moves import MoveLibrary

MEDIUM_UNIT: float

class AcceptorType(Enum):
    HILL_CLIMBING = ...
    LATE_ACCEPTANCE = ...
    ENTITY_TABU = ...
    SIMULATED_ANNEALING = ...
    GREAT_DELUGE = ...
    STEP_COUNTING_HILL_CLIMBING = ...
    RECORD_TO_RECORD_TRAVEL = ...

class SolverConfig:
    """The engine settings of a Python model, by stage of the solve: ``stop``, ``perturbation``, ``strategies``, ``custom_moves``, ``moves``, ``selection``, ``acceptance``, ``ruin_recreate``, ``run``.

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
        """Every setting by group and name."""
        ...

    class Stop:
        """``config.stop``: When the search stops: the first limit reached."""

        time_limit_seconds: float
        """Wall-clock budget (30 s by default). 0 returns the construction (or the
        warm start) unchanged."""
        unimproved_time_limit_seconds: float
        step_limit: int
        """0 = no step limit."""
        unimproved_step_limit: int
        target_score: tuple[int, float]
        """(hard, soft) on the engine's two levels (medium folded into soft as
        medium * 1e9 + soft): stop once the best score reaches this. (0, -inf) stops at the
        first feasible solution."""

    stop: Stop
    """When the search stops: the first limit reached."""

    class Perturbation:
        """``config.perturbation``: When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

        enabled: bool
        """On by default."""
        unimproved_steps: int
        min_ruin_fraction: float
        max_ruin_fraction: float
        max_ruin_count: int
        polish_steps: int

    perturbation: Perturbation
    """When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    class Strategies:
        """``config.strategies``: A step's move: built-in strategies, each with its weight as its share of steps (all off by default)."""

        ruin_recreate_weight: float
        """Destroy-and-repair as an ordinary acceptor-judged move. 0 = off."""
        ruin_recreate_max_ruin: int
        descent_weight: float
        """Best-improvement descent. 0 = off."""
        iterated_local_search_weight: float
        """Lists only: ruin a few elements, repair, descend on move previews. 0 = off."""
        iterated_local_search_max_evaluations: int
        """The most move previews one draw of it makes (20,000; the use cases' 5,000,000
        would keep a draw busy for a minute on Python costs)."""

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
        """Assignment: give one entity another value (0.75)."""
        swap_weight: float
        """Assignment: swap two entities' values (0.25)."""
        relocate_weight: float
        """Lists: move one element (0.5)."""
        list_swap_weight: float
        """Lists: swap two elements (0.3)."""
        two_opt_weight: float
        """Lists: reverse a segment of one list (0.2)."""
        or_opt_weight: float
        """Lists: move a short segment (0)."""
        tail_swap_weight: float
        """Lists: exchange two lists' tails (0)."""

    moves: Moves
    """A step's move: the small moves on the steps left, each by its relative weight (0 turns a move off)."""

    class Selection:
        """``config.selection``: What a small move moves: near items, when the model has a distance."""

        nearby_size: int
        """How many nearest items each item keeps (20)."""
        nearby_probability: float
        """How often a move picks among them (0.8). Ignored without a model distance."""

    selection: Selection
    """What a small move moves: near items, when the model has a distance."""

    class Acceptance:
        """``config.acceptance``: Whether the candidate becomes the current solution."""

        rule: AcceptorType
        """Late acceptance by default."""
        late_acceptance_size: int
        """0 = auto: 400."""
        entity_tabu_size: int
        simulated_annealing_starting_temperature: tuple[int, float]
        simulated_annealing_temperature_fraction: float
        great_deluge_water_level_step: tuple[int, float]
        step_counting_hill_climbing_size: int
        record_to_record_start_gap: float
        record_to_record_end_gap: float

    acceptance: Acceptance
    """Whether the candidate becomes the current solution."""

    class RuinRecreate:
        """``config.ruin_recreate``: The ruin operators' adaptive selection, shared by the kick and the strategies that ruin."""

        operator_decay: float
        rewards: list[float]

    ruin_recreate: RuinRecreate
    """The ruin operators' adaptive selection, shared by the kick and the strategies that ruin."""

    class Run:
        """``config.run``: Seeds and debugging aids."""

        random_seed: int
        parallel_solver_count: int
        """Independent starts, each on a thread of its own; the best one wins. More than 1 needs a
        native copy of every constraint (`optimaru.modeling.Model.constraint`): Python functions
        run one at a time."""
        full_assert: bool
        on_new_best: Callable[[int, Any], None] | None
        """Called as on_new_best(step, score); `optimaru.modeling.solve` hands it a
        `optimaru.modeling.Score`."""

    run: Run
    """Seeds and debugging aids."""

def solve_assignment(
    model: dict[str, Any],
    config: SolverConfig,
    values: list[int],
    pinned: list[int],
    on_new_best: Callable[[int, tuple[int, float, float]], Any] | None,
) -> tuple[list[int], tuple[int, float, float]]: ...
def solve_lists(
    model: dict[str, Any],
    config: SolverConfig,
    lists: list[list[int]],
    on_new_best: Callable[[int, tuple[int, float, float]], Any] | None,
) -> tuple[list[list[int]], tuple[int, float, float]]: ...
def score_assignment(model: dict[str, Any], values: list[int]) -> tuple[int, float, float]: ...
def score_lists(model: dict[str, Any], lists: list[list[int]]) -> tuple[int, float, float]: ...
def costs_assignment(model: dict[str, Any], values: list[int]) -> list[dict[str, Any]]: ...
def costs_lists(model: dict[str, Any], lists: list[list[int]]) -> list[dict[str, Any]]: ...
def risk_value(kind: str, alpha: float, totals: list[float]) -> float:
    """The risk measure the engine applies to a scenario constraint's totals."""
