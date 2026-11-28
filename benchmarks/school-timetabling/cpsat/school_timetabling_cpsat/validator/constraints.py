"""The score of the costs `constraint_costs` gives: hard violations, then the weighted penalty."""

from __future__ import annotations

from typing import NamedTuple

from . import HARD


class Score(NamedTuple):
    hard: int
    soft: int


def score(costs: dict[str, int]) -> Score:
    """Minus the hard-violation count, and minus the soft counts weighed by the default
    weights (`ObjectiveWeights`: what both solvers minimise). Higher is better."""
    from teacher_scheduling.solver.config import ObjectiveWeights

    weights = ObjectiveWeights()
    penalty = sum(getattr(weights, name) * count for name, count in costs.items() if name != HARD)
    return Score(-costs[HARD], -penalty)
