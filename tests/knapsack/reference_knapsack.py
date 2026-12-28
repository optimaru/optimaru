"""An independent Python scorer and greedy construction, the oracle of the parity tests.

It imports nothing from the package and works on plain data (``model_dump()`` or the JSON a client sends), with
constraint names of its own. Differences from the C++ side:

- ``constraint_costs`` lists one term per resource, entry, group or dependency; the engine has one total per
  constraint, their sum.
- ``score_costs`` shapes every term and rounds the hard total once; the engine shapes each constraint's total
  and rounds per constraint. The two agree at exponent 1 and integral weights.
- ``maximize_value`` with ``hard=True`` gives a positive hard score; the engine refuses a hard reward.
"""

from __future__ import annotations

import math
from collections.abc import Mapping, Sequence
from typing import Any

#: In the engine's catalog order.
REFERENCE_NAMES = (
    "capacity",
    "resource_capacities",
    "mandatory_items",
    "forbidden_items",
    "selection_group_bounds",
    "item_dependencies",
    "maximize_value",
)

#: Name -> (hard, weight).
REFERENCE_DEFAULTS = {
    "capacity": (True, 1.0),
    "resource_capacities": (True, 1.0),
    "mandatory_items": (True, 1.0),
    "forbidden_items": (True, 1.0),
    "selection_group_bounds": (True, 1.0),
    "item_dependencies": (True, 1.0),
    "maximize_value": (False, 1.0),
}

#: Reference name -> engine name.
ENGINE_NAME = {
    "capacity": "knapsack_capacity_cost",
    "resource_capacities": "resource_capacity_cost",
    "mandatory_items": "mandatory_items_cost",
    "forbidden_items": "forbidden_items_cost",
    "selection_group_bounds": "selection_group_bounds_cost",
    "item_dependencies": "item_dependency_cost",
    "maximize_value": "selected_value_cost",
}


def _items(problem: Mapping[str, Any]) -> list[Mapping[str, Any]]:
    return list(problem.get("items", []))


def constraint_costs(problem: Mapping[str, Any]) -> dict[str, list]:
    """Raw terms by reference name."""
    items = _items(problem)
    weight = sum(item["weight"] for item in items if item.get("selected", False))
    value = sum(item["value"] for item in items if item.get("selected", False))
    selected = {item["id"] for item in items if item.get("selected", False)}
    resource_capacities = dict(problem.get("resource_capacities", {}))
    usage = {
        resource: sum(
            dict(item.get("resource_usage", {})).get(resource, 0) for item in items if item.get("selected", False)
        )
        for resource in resource_capacities
    }
    group_costs = []
    for group in problem.get("selection_groups", []):
        count = len(selected.intersection(group["item_ids"]))
        maximum = len(group["item_ids"]) if group.get("max_selected") is None else group["max_selected"]
        group_costs.append(max(0, group.get("min_selected", 0) - count) + max(0, count - maximum))
    return {
        "capacity": [max(0, weight - problem["capacity"])],
        "resource_capacities": [
            max(0, usage[resource] - capacity) for resource, capacity in resource_capacities.items()
        ],
        "mandatory_items": [int(item_id not in selected) for item_id in problem.get("mandatory_items", [])],
        "forbidden_items": [int(item_id in selected) for item_id in problem.get("forbidden_items", [])],
        "selection_group_bounds": group_costs,
        "item_dependencies": [
            int(item["id"] in selected and required not in selected)
            for item in items
            for required in item.get("requires", [])
        ],
        "maximize_value": [-value],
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


def totals(problem: Mapping[str, Any]) -> tuple[int, int]:
    """``(total_weight, total_value)`` of the selection."""
    items = _items(problem)
    return (
        sum(item["weight"] for item in items if item.get("selected", False)),
        sum(item["value"] for item in items if item.get("selected", False)),
    )


def greedy_selection(problem: Mapping[str, Any], decided: Mapping[str, bool] | None = None) -> list[bool]:
    """Items by descending value / weight (ties in item order) while the weight fits the capacity. Items in
    ``decided`` keep their value.
    """
    items = _items(problem)
    decided = decided or {}
    order = sorted(range(len(items)), key=lambda i: items[i]["value"] / items[i]["weight"], reverse=True)
    selection = [decided.get(item["id"], False) for item in items]
    load = sum(item["weight"] for item, chosen in zip(items, selection, strict=True) if chosen)
    for index in order:
        if items[index]["id"] not in decided and load + items[index]["weight"] <= problem["capacity"]:
            selection[index] = True
            load += items[index]["weight"]
    return selection
