"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`bp.solve(problem)`) enables all five constraints at their default
weights. This module is the alternative path next to it: pick constraints, change
weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.bin_packing as bp
    from optimaru.bin_packing.constraints import BinCapacityCost, UsedBinsCost, get_constraints

    bp.solve(problem, constraints=get_constraints())              # the defaults as-is
    bp.solve(problem, constraints=[                                # picked
        BinCapacityCost(), UsedBinsCost(weight=10),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``bin_capacity_cost``
is ``BinCapacityCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1 for every bin-packing constraint but the
               opt-in LoadBalanceCost, which is 0). The problem carries no
               weights; ``bp.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| ** exponent``.
               Applied per BIN for the four per-bin constraints, and on the bin
               count for UsedBinsCost.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a bin below the offset — an empty one
               (cost 0) included, every bin 0 .. item count - 1 — lowers the
               penalty, and a bin count below it does too. With an offset it is
               refused on hard (the three per-bin constraints by default), because
               hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs (its level included) and the picks add up. Every bin costs 1, and every bin beyond the tenth
100 on top::

    bp.solve(problem, constraints=[
        *get_constraints(),
        UsedBinsCost(weight=100, offset=10),
    ])

``bp.constraint_costs(problem, picks)`` keys the second pick ``"used_bins_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``BinCapacityCost`` -> ``bin_capacity_cost``). The core derives them mechanically,
so there is no hand-maintained alias table — check them with `bp.list_constraints()`.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import enterprise_constraints as _enterprise_constraints

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.bin_capacity_cost import BinCapacityCost
from ._constraints.color_conflict_cost import ColorConflictCost
from ._constraints.item_conflict_cost import ItemConflictCost
from ._constraints.load_balance_cost import LoadBalanceCost
from ._constraints.used_bins_cost import UsedBinsCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.bin_load_balance_cost import BinLoadBalanceCost
from ._constraints.item_group_split_cost import ItemGroupSplitCost
from ._constraints.max_items_per_bin_cost import MaxItemsPerBinCost
from ._constraints.bin_extra_capacity_cost import BinExtraCapacityCost
from ._constraints.max_distinct_classes_per_bin_cost import MaxDistinctClassesPerBinCost
from ._constraints.ship_alone_cost import ShipAloneCost
from ._constraints.allowed_bin_cost import AllowedBinCost
from ._constraints.bin_price_cost import BinPriceCost
from ._constraints.min_bin_fill_cost import MinBinFillCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AllowedBinCost",
    "BinCapacityCost",
    "BinExtraCapacityCost",
    "BinLoadBalanceCost",
    "BinPriceCost",
    "ColorConflictCost",
    "Constraint",
    "DisruptionCost",
    "ItemConflictCost",
    "ItemGroupSplitCost",
    "Level",
    "LoadBalanceCost",
    "MaxDistinctClassesPerBinCost",
    "MaxItemsPerBinCost",
    "MinBinFillCost",
    "Score",
    "ShipAloneCost",
    "UsedBinsCost",
    "allowed_bin_cost",
    "bin_capacity_cost",
    "bin_extra_capacity_cost",
    "bin_load_balance_cost",
    "bin_price_cost",
    "color_conflict_cost",
    "disruption_cost",
    "enterprise_constraints",
    "get_constraints",
    "item_conflict_cost",
    "item_group_split_cost",
    "load_balance_cost",
    "max_distinct_classes_per_bin_cost",
    "max_items_per_bin_cost",
    "min_bin_fill_cost",
    "score",
    "ship_alone_cost",
    "used_bins_cost",
]


#: Ready-made default instances (``bin_capacity_cost`` is ``BinCapacityCost()``).
bin_capacity_cost = BinCapacityCost()
color_conflict_cost = ColorConflictCost()
item_conflict_cost = ItemConflictCost()
load_balance_cost = LoadBalanceCost()
used_bins_cost = UsedBinsCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (bin_capacity_cost, color_conflict_cost, item_conflict_cost, load_balance_cost, used_bins_cost)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


bin_load_balance_cost = BinLoadBalanceCost()
item_group_split_cost = ItemGroupSplitCost()
max_items_per_bin_cost = MaxItemsPerBinCost()
bin_extra_capacity_cost = BinExtraCapacityCost()
max_distinct_classes_per_bin_cost = MaxDistinctClassesPerBinCost()
ship_alone_cost = ShipAloneCost()
allowed_bin_cost = AllowedBinCost()
bin_price_cost = BinPriceCost()
min_bin_fill_cost = MinBinFillCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all five default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([BinCapacityCost(), ColorConflictCost(), ItemConflictCost(), UsedBinsCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `bp.constraint_costs(problem)` returns: per constraint, the
    **raw** cost of each bin (``used_bins_cost``: the one bin count), before weight,
    exponent, offset and level rounding. Fetch it once and rescore with different
    weights without re-solving::

        raw = bp.constraint_costs(problem)
        score(raw)                                    # default set
        score(raw, [BinCapacityCost(), UsedBinsCost(weight=10)])
        score(raw, [UsedBinsCost(), UsedBinsCost(weight=100, offset=10)])

    No solver and no search are involved. The arithmetic matches the engine —
    each bin contributes ``weight * shape(cost, exponent, offset, clip)`` and hard
    contributions are **rounded per bin** before summing (the same order as the
    engine). A second pick of a constraint reads the same raw costs with its own
    knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
