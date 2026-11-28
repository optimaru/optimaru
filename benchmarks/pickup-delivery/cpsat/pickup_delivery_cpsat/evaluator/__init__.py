"""Scores a pickup-delivery plan independently of both solvers, for the comparison.

The plan's routes are rechecked by the public runner's `rescore` (pairing, pickup before
dropoff on one vehicle, capacity, every time window and the depot horizon) on the requests
it serves, and the requests it leaves out are counted. Distance is the Li & Lim round trip,
every leg rounded to a tenth of a unit, as in `public_benchmark`. A plan that breaks a rule
on what it serves raises ValueError: a bug in a solver or the adapter, not a score.

This module has the shape the comparison runner asks of a use case package
(`constraint_costs`, and `constraints.score` beside it), so the benchmark names it as its
`PACKAGE`. For the engine's answers the runner also compares the score computed here with the
one the engine reported itself (its unassigned requests and driving time).
"""

from __future__ import annotations

from typing import Any

__all__ = ["DISTANCE", "UNSERVED", "VEHICLES", "constraint_costs"]

#: The keys of the costs.
UNSERVED, VEHICLES, DISTANCE = "unserved_requests", "vehicles", "distance"


def constraint_costs(plan: Any) -> dict[str, float]:
    """The requests `plan.solution` leaves out, the vehicles it uses and its distance.

    `plan` has `instance` (a `PdptwInstance`), `selected` (its request pairs) and `solution`
    (a `PdpSolution` of either solver).
    """
    from ..public_benchmark import DISTANCE_SCALE, rescore

    routed = {int(stop.stop_id) for stops in plan.solution.routes.values() for stop in stops}
    served = tuple(pair for pair in plan.selected if pair[0].id in routed and pair[1].id in routed)
    requested = {node.id for pair in plan.selected for node in pair}
    if unknown := routed - requested:
        raise ValueError(f"stops {sorted(unknown)} are routed but belong to no request of the instance")
    if halves := routed - {node.id for pair in served for node in pair}:
        raise ValueError(f"stops {sorted(halves)} are routed without the other stop of their request")
    used, distance = rescore(plan.instance, served, plan.solution.routes)
    return {UNSERVED: len(plan.selected) - len(served), VEHICLES: used, DISTANCE: distance / DISTANCE_SCALE}
