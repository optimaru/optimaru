"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`knapsack.solve(problem)`) scores every default constraint at
its default weight. This module is the alternative path next to it: pick
constraints, change weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    from optimaru import knapsack
    from optimaru.knapsack.constraints import (
        KnapsackCapacityCost, MandatoryItemsCost, SelectedValueCost, get_constraints,
    )

    solved = knapsack.solve(problem, constraints=get_constraints())  # defaults as-is
    picks = [
        SelectedValueCost(weight=2) if spec.name == "selected_value_cost" else spec
        for spec in get_constraints()
    ]
    solved = knapsack.solve(problem, constraints=picks)                     # one default changed
    solved = knapsack.solve(problem, constraints=[  # picked
        KnapsackCapacityCost(), MandatoryItemsCost(), SelectedValueCost(),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances:
``knapsack_capacity_cost`` is ``KnapsackCapacityCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1 for every knapsack constraint). The problem carries no
               weights; ``knapsack.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
               ``SelectedValueCost`` is a reward and always soft:
               ``level="hard"`` raises ValueError.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| ** exponent``
               on each constraint's single total (every knapsack constraint is
               global), e.g. the summed resource overflow.
- ``offset``   (keyword) shifts that shaping of the total; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a total below the offset — a raw 0
               included — lowers the penalty. With an offset it is refused on
               hard (the six penalties by default), because hard 0 must mean no
               violation. On the ``SelectedValueCost`` reward
               (raw ``-value``) a threshold offset rewards only the value beyond it,
               a literal one adds ``offset`` to the reward.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs (its level included) and the picks add up. The resource overflow plus its
square beyond 10 units::

    solved = knapsack.solve(problem, constraints=[
        KnapsackCapacityCost(),
        ResourceCapacityCost(),
        ResourceCapacityCost(exponent=2, offset=10),
        SelectedValueCost(),
    ])

``knapsack.constraint_costs(problem, picks)`` keys the second pick
``"resource_capacity_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``KnapsackCapacityCost`` -> ``knapsack_capacity_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`knapsack.list_constraints()`.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.knapsack_capacity_cost import KnapsackCapacityCost
from ._constraints.resource_capacity_cost import ResourceCapacityCost
from ._constraints.mandatory_items_cost import MandatoryItemsCost
from ._constraints.forbidden_items_cost import ForbiddenItemsCost
from ._constraints.selection_group_bounds_cost import SelectionGroupBoundsCost
from ._constraints.item_dependency_cost import ItemDependencyCost
from ._constraints.selected_value_cost import SelectedValueCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "Constraint",
    "DisruptionCost",
    "ForbiddenItemsCost",
    "ItemDependencyCost",
    "KnapsackCapacityCost",
    "Level",
    "MandatoryItemsCost",
    "ResourceCapacityCost",
    "Score",
    "SelectedValueCost",
    "SelectionGroupBoundsCost",
    "disruption_cost",
    "forbidden_items_cost",
    "get_constraints",
    "item_dependency_cost",
    "knapsack_capacity_cost",
    "mandatory_items_cost",
    "resource_capacity_cost",
    "score",
    "selected_value_cost",
    "selection_group_bounds_cost",
]


#: Ready-made default instances (``knapsack_capacity_cost`` is ``KnapsackCapacityCost()``).
knapsack_capacity_cost = KnapsackCapacityCost()
resource_capacity_cost = ResourceCapacityCost()
mandatory_items_cost = MandatoryItemsCost()
forbidden_items_cost = ForbiddenItemsCost()
selection_group_bounds_cost = SelectionGroupBoundsCost()
item_dependency_cost = ItemDependencyCost()
selected_value_cost = SelectedValueCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    knapsack_capacity_cost,
    resource_capacity_cost,
    mandatory_items_cost,
    forbidden_items_cost,
    selection_group_bounds_cost,
    item_dependency_cost,
    selected_value_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, every default constraint.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored. To change just one default, include the remaining defaults unchanged::

        picks = [
            SelectedValueCost(weight=2) if spec.name == "selected_value_cost" else spec
            for spec in get_constraints()
        ]
        get_constraints(picks)

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `knapsack.constraint_costs(problem)` returns: per constraint
    its **raw** total (a one-element list), before weight, exponent, offset and level
    rounding. Fetch it once and rescore with different weights without re-solving::

        raw = knapsack.constraint_costs(problem)
        score(raw)                                              # default set
        score(raw, [KnapsackCapacityCost(), SelectedValueCost(weight=2)])
        score(raw, [MandatoryItemsCost(), MandatoryItemsCost(exponent=2, offset=1)])

    No solver and no search are involved. The arithmetic matches the engine —
    each constraint contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per constraint** before summing (the same order
    as the engine; rounding the total afterwards gives different values for
    fractional hard weights). A second pick of a constraint reads the same raw total
    with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError; so do
    ``level="medium"`` (no medium level here) and ``level="hard"`` on the
    ``selected_value_cost`` reward.
    """
    return score_costs(costs, get_constraints(constraints))
