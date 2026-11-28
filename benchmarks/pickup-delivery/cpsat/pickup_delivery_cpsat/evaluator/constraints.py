"""The score of the costs `constraint_costs` gives: requests left out, then distance."""

from __future__ import annotations

from typing import NamedTuple

from . import DISTANCE, UNSERVED


class Score(NamedTuple):
    hard: float
    soft: float


def score(costs: dict[str, float]) -> Score:
    """Minus the requests left out, and minus the distance (Li & Lim units): every request
    served first, then the shortest routes, as both solvers are asked. Higher is better; the
    vehicle count is no part of it."""
    return Score(-costs[UNSERVED], -costs[DISTANCE])
