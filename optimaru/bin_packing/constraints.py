"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `bp.solve(problem)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.bin_packing as bp
    from optimaru.bin_packing.constraints import BinCapacityCost, UsedBinsCost, get_constraints

    bp.solve(problem, constraints=get_constraints())                              # the defaults
    bp.solve(problem, constraints=[BinCapacityCost(), UsedBinsCost(weight=10)])   # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`bp.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a bin, an empty
one too; UsedBinsCost has one total, the number of bins. LoadBalanceCost has
the default weight 0: give it a weight to use it.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Every bin costs
1, each one beyond the tenth 100 more::

    bp.solve(problem, constraints=[
        *get_constraints(),
        UsedBinsCost(weight=100, offset=10),
    ])
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import enterprise_constraints as _enterprise_constraints

# In definition order, the order of the reference docs.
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


# The Enterprise edition's constraints, solved on the optimaru API. This engine checks their parameters and
# raises optimaru.EnterpriseOnlyError when asked to score one.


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
    """The Enterprise edition's constraints of this use case, one ready-made instance each.

    An Enterprise account solves them on the optimaru API; this engine raises `optimaru.EnterpriseOnlyError` for
    them.
    """
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([BinCapacityCost(), ColorConflictCost(), ItemConflictCost(), UsedBinsCost(weight=10)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `bp.constraint_costs(problem)` returns. Fetch it once and rescore it with other weights::

        raw = bp.constraint_costs(problem)
        score(raw)                                    # default set
        score(raw, [BinCapacityCost(), UsedBinsCost(weight=10)])
        score(raw, [UsedBinsCost(), UsedBinsCost(weight=100, offset=10)])

    The result equals the engine's: each bin contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per bin. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
