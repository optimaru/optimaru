"""An independent Python scorer and start partition, the oracle of the parity tests.

It imports nothing from the package and works on plain data (``model_dump()`` or the JSON a client sends), with
constraint names of its own. Differences from the C++ side:

- ``constraint_costs`` lists one 0/1 term per fixed vertex and pair; the engine has one cost per side. The sums
  are equal on every complete partition.
- ``score_costs`` shapes every term and rounds the hard total once; the engine shapes and rounds per side. The
  two agree at exponent 1 and integral weights.
- A vertex missing from ``partition`` is a side of its own for the cut and the pairs, and on side 0 for the
  sizes; the package refuses to score a partial partition.
- ``maximize_cut_weight`` with ``hard=True`` gives a positive hard score; the engine refuses a hard reward.
"""

from __future__ import annotations

import math
from collections.abc import Mapping, Sequence
from typing import Any

#: Every constraint of the oracle.
REFERENCE_NAMES = (
    "fixed_partition",
    "same_partition_pairs",
    "different_partition_pairs",
    "partition_size_bounds",
    "partition_balance",
    "maximize_cut_weight",
)

#: Name -> (hard, weight).
REFERENCE_DEFAULTS = {
    "fixed_partition": (True, 1.0),
    "same_partition_pairs": (True, 1.0),
    "different_partition_pairs": (True, 1.0),
    "partition_size_bounds": (True, 1.0),
    "partition_balance": (False, 0.0),
    "maximize_cut_weight": (False, 1.0),
}

#: Reference name -> engine name.
ENGINE_NAME = {
    "fixed_partition": "fixed_partition_cost",
    "same_partition_pairs": "same_partition_pairs_cost",
    "different_partition_pairs": "different_partition_pairs_cost",
    "partition_size_bounds": "partition_size_bounds_cost",
    "partition_balance": "partition_imbalance_cost",
    "maximize_cut_weight": "cut_weight_cost",
}


def _pairs(problem: Mapping[str, Any], key: str) -> list[tuple[str, str]]:
    return [(pair["first"], pair["second"]) for pair in problem.get(key, [])]


def constraint_costs(problem: Mapping[str, Any]) -> dict[str, list]:
    """Raw terms by reference name."""
    vertices = list(problem["vertices"])
    partition = dict(problem.get("partition", {}))
    edges = list(problem.get("edges", []))
    fixed = dict(problem.get("fixed_partition", {}))
    cut = sum(edge.get("weight", 1) for edge in edges if partition.get(edge["source"]) != partition.get(edge["target"]))
    side_one = sum(partition.get(vertex, 0) == 1 for vertex in vertices)
    side_zero = len(vertices) - side_one
    min_size = problem.get("min_partition_size")
    max_size = problem.get("max_partition_size")
    minimum = 0 if min_size is None else min_size
    maximum = len(vertices) if max_size is None else max_size
    return {
        "fixed_partition": [int(partition.get(vertex) != side) for vertex, side in fixed.items()],
        "same_partition_pairs": [
            int(partition.get(first) != partition.get(second))
            for first, second in _pairs(problem, "same_partition_pairs")
        ],
        "different_partition_pairs": [
            int(partition.get(first) == partition.get(second))
            for first, second in _pairs(problem, "different_partition_pairs")
        ],
        "partition_size_bounds": [
            max(0, minimum - side_zero) + max(0, side_zero - maximum),
            max(0, minimum - side_one) + max(0, side_one - maximum),
        ],
        "partition_balance": [abs(side_zero - side_one)],
        "maximize_cut_weight": [-cut],
    }


def cut_weight(problem: Mapping[str, Any]) -> int:
    return -constraint_costs(problem)["maximize_cut_weight"][0]


def score_costs(
    costs: Mapping[str, Sequence[float]],
    constraints: Sequence[Mapping[str, Any]] | None = None,
) -> tuple[int, float]:
    """Score raw terms as ``(hard, soft)``.

    A pick is ``{"name": <reference name>, "weight": float | None, "hard": bool | None, "exponent": float}``,
    None = the default; ``constraints`` None = every default.
    """
    selected = (
        [{"name": name, "weight": None, "hard": None, "exponent": 1.0} for name in REFERENCE_NAMES]
        if constraints is None
        else list(constraints)
    )
    if not selected:
        raise ValueError("constraints must not be empty (pass None for defaults)")
    hard = 0.0
    soft = 0.0
    for constraint in selected:
        name = constraint["name"]
        if name not in costs:
            raise ValueError(f"unknown constraint: {name}")
        raw = costs[name]
        default_hard, default_weight = REFERENCE_DEFAULTS[name]
        weight = default_weight if constraint.get("weight") is None else constraint["weight"]
        is_hard = default_hard if constraint.get("hard") is None else constraint["hard"]
        exponent = constraint.get("exponent", 1.0)
        if exponent <= 0:
            raise ValueError("constraint exponent must be positive")
        total = sum(math.copysign(abs(value) ** exponent, value) for value in raw)
        if is_hard:
            hard += weight * total
        else:
            soft += weight * total
    rounded_hard = int(math.floor(hard + 0.5) if hard >= 0 else math.ceil(hard - 0.5))
    return -rounded_hard, -soft if soft else 0.0


def calculate_score(
    problem: Mapping[str, Any], constraints: Sequence[Mapping[str, Any]] | None = None
) -> tuple[int, float]:
    return score_costs(constraint_costs(problem), constraints)


def start_partition(problem: Mapping[str, Any]) -> dict[str, int]:
    """The partition the search starts from: vertex i on side i % 2, a fixed vertex on its side. With
    ``warm_start`` every ``partition`` entry overrides both, even against a fixed side.
    """
    vertices = list(problem["vertices"])
    initial = [index % 2 for index in range(len(vertices))]
    index_of = {vertex: index for index, vertex in enumerate(vertices)}
    for vertex, side in dict(problem.get("fixed_partition", {})).items():
        initial[index_of[vertex]] = side
    if problem.get("warm_start", False):
        for vertex, side in dict(problem.get("partition", {})).items():
            initial[index_of[vertex]] = side
    return dict(zip(vertices, initial, strict=True))
