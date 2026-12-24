"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`max_cut.solve(problem)`) scores every default constraint at
its default weight. This module is the alternative path next to it: pick
constraints, change weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    from optimaru import max_cut
    from optimaru.max_cut.constraints import (
        CutWeightCost, PartitionImbalanceCost, PartitionSizeBoundsCost, get_constraints,
    )

    problem = max_cut.solve(problem, constraints=get_constraints())                       # defaults as-is
    picks = [
        PartitionImbalanceCost(weight=2) if spec.name == "partition_imbalance_cost" else spec
        for spec in get_constraints()
    ]
    problem = max_cut.solve(problem, constraints=picks)                     # one default changed
    problem = max_cut.solve(problem, constraints=[PartitionSizeBoundsCost(), CutWeightCost()])   # picked

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``cut_weight_cost`` is
``CutWeightCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1, except ``PartitionImbalanceCost``: 0, an opt-in
               objective). The problem carries no weights;
               ``max_cut.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
               ``CutWeightCost`` is a reward and always soft: ``level="hard"``
               raises ValueError.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| ** exponent``.
               The four unit constraints (fixed, same-side, different-side,
               size bounds) shape each SIDE's cost; the two globals (imbalance,
               cut) their single total.
- ``offset``   (keyword) shifts that shaping, per side or on the total; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a side (or total) below the offset — a
               raw 0 included — lowers the penalty; a unit constraint charges both
               sides. With an offset it is refused on hard (the four unit
               constraints by default), because hard 0 must mean no violation.
               On the ``CutWeightCost`` reward (raw ``-cut``) a threshold
               offset rewards only the cut beyond it, a literal one adds ``offset``
               to the reward.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs (its level included) and the picks add up. The imbalance plus its square
beyond 2 vertices::

    problem = max_cut.solve(problem, constraints=[
        *(spec for spec in get_constraints() if spec.name != "partition_imbalance_cost"),
        PartitionImbalanceCost(weight=1),
        PartitionImbalanceCost(weight=5, exponent=2, offset=2),
    ])

``max_cut.constraint_costs(problem, picks)`` keys the second pick
``"partition_imbalance_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``FixedPartitionCost`` -> ``fixed_partition_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`max_cut.list_constraints()`.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.fixed_partition_cost import FixedPartitionCost
from ._constraints.same_partition_pairs_cost import SamePartitionPairsCost
from ._constraints.different_partition_pairs_cost import DifferentPartitionPairsCost
from ._constraints.partition_size_bounds_cost import PartitionSizeBoundsCost
from ._constraints.partition_imbalance_cost import PartitionImbalanceCost
from ._constraints.cut_weight_cost import CutWeightCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "Constraint",
    "CutWeightCost",
    "DifferentPartitionPairsCost",
    "DisruptionCost",
    "FixedPartitionCost",
    "Level",
    "PartitionImbalanceCost",
    "PartitionSizeBoundsCost",
    "SamePartitionPairsCost",
    "Score",
    "cut_weight_cost",
    "different_partition_pairs_cost",
    "disruption_cost",
    "fixed_partition_cost",
    "get_constraints",
    "partition_imbalance_cost",
    "partition_size_bounds_cost",
    "same_partition_pairs_cost",
    "score",
]


#: Ready-made default instances (``cut_weight_cost`` is ``CutWeightCost()``).
fixed_partition_cost = FixedPartitionCost()
same_partition_pairs_cost = SamePartitionPairsCost()
different_partition_pairs_cost = DifferentPartitionPairsCost()
partition_size_bounds_cost = PartitionSizeBoundsCost()
partition_imbalance_cost = PartitionImbalanceCost()
cut_weight_cost = CutWeightCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    fixed_partition_cost,
    same_partition_pairs_cost,
    different_partition_pairs_cost,
    partition_size_bounds_cost,
    partition_imbalance_cost,
    cut_weight_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, every default constraint.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored. To change just one default, include the remaining defaults unchanged::

        picks = [
            PartitionImbalanceCost(weight=2) if spec.name == "partition_imbalance_cost" else spec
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

    ``costs`` is what `max_cut.constraint_costs(problem)` returns: per constraint
    its **raw** costs (per side for the four unit constraints, one total for the
    imbalance and the cut), before weight, exponent, offset and level rounding. Fetch
    it once and rescore with different weights without re-solving::

        raw = max_cut.constraint_costs(problem)
        score(raw)                                              # default set
        score(raw, [PartitionSizeBoundsCost(), PartitionImbalanceCost(weight=2), CutWeightCost()])
        score(raw, [CutWeightCost(), CutWeightCost(weight=0.5, offset=10)])

    No solver and no search are involved. The arithmetic matches the engine —
    each side (or global total) contributes ``weight * shape(cost, exponent, offset,
    clip)`` and hard contributions are **rounded per side** before summing (the same
    order as the engine; rounding the total afterwards gives different values for
    fractional hard weights). A second pick of a constraint reads the same raw costs
    with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError; so do
    ``level="medium"`` (no medium level here) and ``level="hard"`` on the
    ``cut_weight_cost`` reward.
    """
    return score_costs(costs, get_constraints(constraints))
