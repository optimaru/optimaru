"""Every constraint of `optimaru.order_picking`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.distance_from_last_pick_task_to_path_origin_cost import DistanceFromLastPickTaskToPathOriginCost
from ._constraints.distance_from_previous_pick_task_cost import DistanceFromPreviousPickTaskCost
from ._constraints.max_orders_per_trolley_cost import MaxOrdersPerTrolleyCost
from ._constraints.max_picks_per_trolley_cost import MaxPicksPerTrolleyCost
from ._constraints.max_trolley_distance_cost import MaxTrolleyDistanceCost
from ._constraints.max_trolley_duration_cost import MaxTrolleyDurationCost
from ._constraints.min_trolley_load_cost import MinTrolleyLoadCost
from ._constraints.order_completion_time_cost import OrderCompletionTimeCost
from ._constraints.order_deadline_cost import OrderDeadlineCost
from ._constraints.order_split_by_trolley_cost import OrderSplitByTrolleyCost
from ._constraints.pick_precedence_cost import PickPrecedenceCost
from ._constraints.pick_zone_cost import PickZoneCost
from ._constraints.priority_order_cost import PriorityOrderCost
from ._constraints.trolley_capacity_cost import TrolleyCapacityCost
from ._constraints.trolley_mixing_cost import TrolleyMixingCost
from ._constraints.trolley_weight_cost import TrolleyWeightCost
from ._constraints.trolley_workload_balance_cost import TrolleyWorkloadBalanceCost

__all__ = [
    "DisruptionCost",
    "DistanceFromLastPickTaskToPathOriginCost",
    "DistanceFromPreviousPickTaskCost",
    "MaxOrdersPerTrolleyCost",
    "MaxPicksPerTrolleyCost",
    "MaxTrolleyDistanceCost",
    "MaxTrolleyDurationCost",
    "MinTrolleyLoadCost",
    "OrderCompletionTimeCost",
    "OrderDeadlineCost",
    "OrderSplitByTrolleyCost",
    "PickPrecedenceCost",
    "PickZoneCost",
    "PriorityOrderCost",
    "TrolleyCapacityCost",
    "TrolleyMixingCost",
    "TrolleyWeightCost",
    "TrolleyWorkloadBalanceCost",
    "disruption_cost",
    "distance_from_last_pick_task_to_path_origin_cost",
    "distance_from_previous_pick_task_cost",
    "max_orders_per_trolley_cost",
    "max_picks_per_trolley_cost",
    "max_trolley_distance_cost",
    "max_trolley_duration_cost",
    "min_trolley_load_cost",
    "order_completion_time_cost",
    "order_deadline_cost",
    "order_split_by_trolley_cost",
    "pick_precedence_cost",
    "pick_zone_cost",
    "priority_order_cost",
    "trolley_capacity_cost",
    "trolley_mixing_cost",
    "trolley_weight_cost",
    "trolley_workload_balance_cost",
]

disruption_cost = DisruptionCost()
distance_from_last_pick_task_to_path_origin_cost = DistanceFromLastPickTaskToPathOriginCost()
distance_from_previous_pick_task_cost = DistanceFromPreviousPickTaskCost()
max_orders_per_trolley_cost = MaxOrdersPerTrolleyCost()
max_picks_per_trolley_cost = MaxPicksPerTrolleyCost()
max_trolley_distance_cost = MaxTrolleyDistanceCost()
max_trolley_duration_cost = MaxTrolleyDurationCost()
min_trolley_load_cost = MinTrolleyLoadCost()
order_completion_time_cost = OrderCompletionTimeCost()
order_deadline_cost = OrderDeadlineCost()
order_split_by_trolley_cost = OrderSplitByTrolleyCost()
pick_precedence_cost = PickPrecedenceCost()
pick_zone_cost = PickZoneCost()
priority_order_cost = PriorityOrderCost()
trolley_capacity_cost = TrolleyCapacityCost()
trolley_mixing_cost = TrolleyMixingCost()
trolley_weight_cost = TrolleyWeightCost()
trolley_workload_balance_cost = TrolleyWorkloadBalanceCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
