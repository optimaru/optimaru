"""An independent Python scorer, the oracle of the parity tests.

It imports nothing from the package and works on plain data (``model_dump()`` or the JSON a client sends), with
constraint names of its own. Differences from the C++ side:

- ``constraint_costs`` lists ``fixed_assignments`` once per fixed location and ``forbidden_assignments`` once
  per ``assignment`` entry, in the order of those dicts; the engine lists both per location, with zeros. The
  non-zero terms are the same, so the totals agree for every exponent. A missing location raises ``KeyError``.
- One facility at two locations is scored here; ``to_core()`` refuses it with ``ValueError``.
- ``score_costs`` rounds the hard total once; the engine rounds per location. The two differ only for fractional
  values: a fractional hard weight, or an exponent on ``location_capacity_cost`` (costs ``[2, 2]`` at exponent
  0.5: ``-2`` in the engine, ``-3`` here).
"""

from __future__ import annotations

import math
from collections.abc import Mapping, Sequence
from typing import Any

#: Every constraint of the oracle.
REFERENCE_NAMES = (
    "fixed_assignments",
    "forbidden_assignments",
    "location_capacities",
    "minimize_assignment_cost",
    "minimize_flow_distance",
)

#: Name -> (hard, weight).
REFERENCE_DEFAULTS = {
    "fixed_assignments": (True, 1.0),
    "forbidden_assignments": (True, 1.0),
    "location_capacities": (True, 1.0),
    "minimize_assignment_cost": (False, 1.0),
    "minimize_flow_distance": (False, 1.0),
}

#: Reference name -> engine name.
ENGINE_NAME = {
    "fixed_assignments": "pinned_assignments_cost",
    "forbidden_assignments": "forbidden_assignments_cost",
    "location_capacities": "location_capacity_cost",
    "minimize_assignment_cost": "assignment_cost",
    "minimize_flow_distance": "flow_distance_cost",
}


def constraint_costs(problem: Mapping[str, Any]) -> dict[str, list[int]]:
    """Raw terms by reference name."""
    facilities = list(problem["facilities"])
    locations = list(problem["locations"])
    flows = problem["flows"]
    distances = problem["distances"]
    assignment_costs = problem.get("assignment_costs")
    assignment = dict(problem.get("assignment") or {})
    fixed_assignments = dict(problem.get("fixed_assignments") or {})
    forbidden_rows = list(problem.get("forbidden_assignments") or [])
    facility_demands = dict(problem.get("facility_demands") or {})
    location_capacities = dict(problem.get("location_capacities") or {})

    facility_index = {name: index for index, name in enumerate(facilities)}
    permutation = [facility_index[assignment[location]] for location in locations]
    cost = sum(
        distances[i][j] * flows[permutation[i]][permutation[j]]
        for i in range(len(permutation))
        for j in range(len(permutation))
    )
    assignment_cost = 0
    if assignment_costs is not None:
        assignment_cost = sum(
            assignment_costs[facility_index[assignment[location]]][location_index]
            for location_index, location in enumerate(locations)
        )
    forbidden = {(row["location"], row["facility"]) for row in forbidden_rows}
    return {
        "fixed_assignments": [
            int(assignment.get(location) != facility) for location, facility in fixed_assignments.items()
        ],
        "forbidden_assignments": [int((location, facility) in forbidden) for location, facility in assignment.items()],
        "location_capacities": [
            max(
                0,
                facility_demands.get(assignment[location], 0)
                - location_capacities.get(location, facility_demands.get(assignment[location], 0)),
            )
            for location in locations
        ],
        "minimize_assignment_cost": [assignment_cost],
        "minimize_flow_distance": [cost],
    }


def score_costs(costs: Mapping[str, Sequence[float]], selection: Sequence[tuple] | None = None) -> tuple[int, float]:
    """Score raw terms as ``(hard, soft)``.

    A pick is ``(reference name, weight | None, hard | None, exponent)``, None = the default; ``selection`` None
    = every default.
    """
    if selection is None:
        selection = [(name, None, None, 1.0) for name in REFERENCE_NAMES]
    if not selection:
        raise ValueError("constraints must not be empty (pass None for defaults)")
    hard = 0.0
    soft = 0.0
    for name, weight, is_hard, exponent in selection:
        if name not in costs:
            raise ValueError(f"unknown constraint: {name}")
        raw = costs[name]
        default_hard, default_weight = REFERENCE_DEFAULTS[name]
        weight = default_weight if weight is None else weight
        is_hard = default_hard if is_hard is None else is_hard
        if exponent <= 0:
            raise ValueError("constraint exponent must be positive")
        total = sum(math.copysign(abs(value) ** exponent, value) for value in raw)
        if is_hard:
            hard += weight * total
        else:
            soft += weight * total
    rounded_hard = int(math.floor(hard + 0.5) if hard >= 0 else math.ceil(hard - 0.5))
    return -rounded_hard, -soft if soft else 0.0


def calculate_score(problem: Mapping[str, Any], selection: Sequence[tuple] | None = None) -> tuple[int, float]:
    return score_costs(constraint_costs(problem), selection)


def total_cost(problem: Mapping[str, Any]) -> int:
    """Flow-distance plus direct cost."""
    costs = constraint_costs(problem)
    return costs["minimize_flow_distance"][0] + costs["minimize_assignment_cost"][0]
