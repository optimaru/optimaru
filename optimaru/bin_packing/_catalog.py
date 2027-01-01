"""Every constraint of `optimaru.bin_packing`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._enterprise_constraint import default_set
from ._constraints.allowed_bin_cost import AllowedBinCost
from ._constraints.bin_capacity_cost import BinCapacityCost
from ._constraints.bin_extra_capacity_cost import BinExtraCapacityCost
from ._constraints.bin_load_balance_cost import BinLoadBalanceCost
from ._constraints.bin_price_cost import BinPriceCost
from ._constraints.color_conflict_cost import ColorConflictCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.item_conflict_cost import ItemConflictCost
from ._constraints.item_group_split_cost import ItemGroupSplitCost
from ._constraints.load_balance_cost import LoadBalanceCost
from ._constraints.max_distinct_classes_per_bin_cost import MaxDistinctClassesPerBinCost
from ._constraints.max_items_per_bin_cost import MaxItemsPerBinCost
from ._constraints.min_bin_fill_cost import MinBinFillCost
from ._constraints.ship_alone_cost import ShipAloneCost
from ._constraints.used_bins_cost import UsedBinsCost

__all__ = [
    "AllowedBinCost",
    "BinCapacityCost",
    "BinExtraCapacityCost",
    "BinLoadBalanceCost",
    "BinPriceCost",
    "ColorConflictCost",
    "DisruptionCost",
    "ItemConflictCost",
    "ItemGroupSplitCost",
    "LoadBalanceCost",
    "MaxDistinctClassesPerBinCost",
    "MaxItemsPerBinCost",
    "MinBinFillCost",
    "ShipAloneCost",
    "UsedBinsCost",
    "allowed_bin_cost",
    "bin_capacity_cost",
    "bin_extra_capacity_cost",
    "bin_load_balance_cost",
    "bin_price_cost",
    "color_conflict_cost",
    "disruption_cost",
    "item_conflict_cost",
    "item_group_split_cost",
    "load_balance_cost",
    "max_distinct_classes_per_bin_cost",
    "max_items_per_bin_cost",
    "min_bin_fill_cost",
    "ship_alone_cost",
    "used_bins_cost",
]

allowed_bin_cost = AllowedBinCost()
bin_capacity_cost = BinCapacityCost()
bin_extra_capacity_cost = BinExtraCapacityCost()
bin_load_balance_cost = BinLoadBalanceCost()
bin_price_cost = BinPriceCost()
color_conflict_cost = ColorConflictCost()
disruption_cost = DisruptionCost()
item_conflict_cost = ItemConflictCost()
item_group_split_cost = ItemGroupSplitCost()
load_balance_cost = LoadBalanceCost()
max_distinct_classes_per_bin_cost = MaxDistinctClassesPerBinCost()
max_items_per_bin_cost = MaxItemsPerBinCost()
min_bin_fill_cost = MinBinFillCost()
ship_alone_cost = ShipAloneCost()
used_bins_cost = UsedBinsCost()

#: What a solve scores unless told otherwise, in list_constraints() order.
DEFAULTS = default_set(globals())
