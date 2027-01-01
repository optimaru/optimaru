"""What the `_core.pyi` of every use case declares alike: the settings that all of them have, by group, and the row of
the constraint catalog. Only the stubs import it; there is no such module at run time.

A stub extends a group with its own settings and with the two that depend on its `Score`, `stop.target_score` and
`run.on_new_best`. It declares a shared setting again only where its text or default differs.
"""

from collections.abc import Sequence
from typing import Literal, NamedTuple

from .moves import MoveLibrary

class Construction:
    """The first solution s0."""

    portfolio: str
    """The construction portfolio: "off" (default), "rotate" (start i of a multi-start run uses construction i mod
    n) or "best" (every start runs every registered construction and keeps the best). Under a portfolio a
    construction stops at the time limit, which may leave elements unassigned or hard constraints broken. See
    docs/build-extensions.md, "Constructions of your own".
    """
    portfolio_seconds: float
    """"best": the wall time all constructions of a start may take together; 0 = a tenth of the time limit. "best" is
    not reproducible for a seed, "rotate" is (while the construction finishes within the time limit).
    """

class Stop:
    """When the search stops: the first limit reached."""

    time_limit_seconds: float
    """Wall-clock budget (30 s). 0 returns the construction (or a complete warm start) unchanged."""
    unimproved_time_limit_seconds: float
    """Stop after this long without a new best; 0 = off."""
    step_limit: int
    """Stop after this many steps; 0 = off."""
    unimproved_step_limit: int
    """Stop after this many steps without a new best; 0 = off."""

class Perturbation:
    """When a stalled search is kicked, and the kick: a large ruin & recreate taken whatever it scores."""

    enabled: bool
    """Kick a stalled search."""
    unimproved_steps: int
    """The least steps without improvement before a kick."""
    min_ruin_fraction: float
    """The smallest share of the entities a kick ruins."""
    max_ruin_fraction: float
    """The largest share of the entities a kick ruins."""
    max_ruin_count: int
    """The most entities a kick ruins."""
    polish_steps: int
    """Hill-climbing steps with small moves after a kick."""

class CustomMoves:
    """A step's move: the use case's own moves, and yours in C++."""

    libraries: Sequence[MoveLibrary]
    """Moves of your own in C++, from `optimaru.moves.build` or `optimaru.moves.load`. None by default. See
    docs/move-libraries.md.
    """
    library_share: float
    """The part of all steps, 0 to 1, that the libraries' moves take together (0.1)."""

class RuinRecreate:
    """The adaptive selection of the ruin operators, shared by the kick and the strategies that ruin."""

    operator_decay: float
    """How slowly the operator weights adapt; higher = slower."""
    rewards: list[float]
    """Four rewards, for the outcomes new best, better, accepted and rejected."""

class Run:
    """Seeds, parallel starts and debugging aids."""

    random_seed: int
    """The same seed gives the same search. With several starts and a target, the start that reaches it first can
    differ between runs.
    """
    parallel_solver_count: int
    """Independent starts, each on its own thread with seed + i; the best wins. A start that reaches
    `stop.target_score` stops the others.
    """
    full_assert: bool
    """Check every incremental score against a full recompute (debugging, much slower)."""

class ConstraintInfo(NamedTuple):
    """One row of the constraint catalog (`constraint_info()`): a constraint's name and its defaults."""

    name: str
    default_level: Literal["hard", "medium", "soft"]
    default_weight: float
    level_flippable: bool
    reward: bool
    default_enabled: bool
