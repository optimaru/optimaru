"""Every constraint of `optimaru.container_loading`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.axle_load_cost import AxleLoadCost
from ._constraints.balance_limit_cost import BalanceLimitCost
from ._constraints.center_of_gravity_height_cost import CenterOfGravityHeightCost
from ._constraints.container_weight_cost import ContainerWeightCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.group_contiguity_cost import GroupContiguityCost
from ._constraints.group_mixing_cost import GroupMixingCost
from ._constraints.group_split_cost import GroupSplitCost
from ._constraints.heavy_on_top_cost import HeavyOnTopCost
from ._constraints.incomplete_group_cost import IncompleteGroupCost
from ._constraints.load_balance_cost import LoadBalanceCost
from ._constraints.max_containers_cost import MaxContainersCost
from ._constraints.mixed_support_cost import MixedSupportCost
from ._constraints.optional_item_cost import OptionalItemCost
from ._constraints.preferred_orientation_cost import PreferredOrientationCost
from ._constraints.segregation_cost import SegregationCost
from ._constraints.shipping_cost import ShippingCost
from ._constraints.single_container_cost import SingleContainerCost
from ._constraints.stacking_load_cost import StackingLoadCost
from ._constraints.stacking_rule_cost import StackingRuleCost
from ._constraints.stop_zone_cost import StopZoneCost
from ._constraints.unloading_order_cost import UnloadingOrderCost
from ._constraints.unplaced_item_cost import UnplacedItemCost
from ._constraints.used_container_cost import UsedContainerCost
from ._constraints.used_height_cost import UsedHeightCost
from ._constraints.used_length_cost import UsedLengthCost

__all__ = [
    "AxleLoadCost",
    "BalanceLimitCost",
    "CenterOfGravityHeightCost",
    "ContainerWeightCost",
    "DisruptionCost",
    "GroupContiguityCost",
    "GroupMixingCost",
    "GroupSplitCost",
    "HeavyOnTopCost",
    "IncompleteGroupCost",
    "LoadBalanceCost",
    "MaxContainersCost",
    "MixedSupportCost",
    "OptionalItemCost",
    "PreferredOrientationCost",
    "SegregationCost",
    "ShippingCost",
    "SingleContainerCost",
    "StackingLoadCost",
    "StackingRuleCost",
    "StopZoneCost",
    "UnloadingOrderCost",
    "UnplacedItemCost",
    "UsedContainerCost",
    "UsedHeightCost",
    "UsedLengthCost",
    "axle_load_cost",
    "balance_limit_cost",
    "center_of_gravity_height_cost",
    "container_weight_cost",
    "disruption_cost",
    "group_contiguity_cost",
    "group_mixing_cost",
    "group_split_cost",
    "heavy_on_top_cost",
    "incomplete_group_cost",
    "load_balance_cost",
    "max_containers_cost",
    "mixed_support_cost",
    "optional_item_cost",
    "preferred_orientation_cost",
    "segregation_cost",
    "shipping_cost",
    "single_container_cost",
    "stacking_load_cost",
    "stacking_rule_cost",
    "stop_zone_cost",
    "unloading_order_cost",
    "unplaced_item_cost",
    "used_container_cost",
    "used_height_cost",
    "used_length_cost",
]

axle_load_cost = AxleLoadCost()
balance_limit_cost = BalanceLimitCost()
center_of_gravity_height_cost = CenterOfGravityHeightCost()
container_weight_cost = ContainerWeightCost()
disruption_cost = DisruptionCost()
group_contiguity_cost = GroupContiguityCost()
group_mixing_cost = GroupMixingCost()
group_split_cost = GroupSplitCost()
heavy_on_top_cost = HeavyOnTopCost()
incomplete_group_cost = IncompleteGroupCost()
load_balance_cost = LoadBalanceCost()
max_containers_cost = MaxContainersCost()
mixed_support_cost = MixedSupportCost()
optional_item_cost = OptionalItemCost()
preferred_orientation_cost = PreferredOrientationCost()
segregation_cost = SegregationCost()
shipping_cost = ShippingCost()
single_container_cost = SingleContainerCost()
stacking_load_cost = StackingLoadCost()
stacking_rule_cost = StackingRuleCost()
stop_zone_cost = StopZoneCost()
unloading_order_cost = UnloadingOrderCost()
unplaced_item_cost = UnplacedItemCost()
used_container_cost = UsedContainerCost()
used_height_cost = UsedHeightCost()
used_length_cost = UsedLengthCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
