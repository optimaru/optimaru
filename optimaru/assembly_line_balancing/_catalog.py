"""Every constraint of `optimaru.assembly_line_balancing`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.different_station_pairs_cost import DifferentStationPairsCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.fixed_task_stations_cost import FixedTaskStationsCost
from ._constraints.forbidden_task_stations_cost import ForbiddenTaskStationsCost
from ._constraints.max_stations_cost import MaxStationsCost
from ._constraints.same_station_groups_cost import SameStationGroupsCost
from ._constraints.station_capacity_cost import StationCapacityCost
from ._constraints.task_precedence_cost import TaskPrecedenceCost
from ._constraints.task_station_bounds_cost import TaskStationBoundsCost
from ._constraints.used_stations_cost import UsedStationsCost
from ._constraints.workload_imbalance_cost import WorkloadImbalanceCost

__all__ = [
    "DifferentStationPairsCost",
    "DisruptionCost",
    "FixedTaskStationsCost",
    "ForbiddenTaskStationsCost",
    "MaxStationsCost",
    "SameStationGroupsCost",
    "StationCapacityCost",
    "TaskPrecedenceCost",
    "TaskStationBoundsCost",
    "UsedStationsCost",
    "WorkloadImbalanceCost",
    "different_station_pairs_cost",
    "disruption_cost",
    "fixed_task_stations_cost",
    "forbidden_task_stations_cost",
    "max_stations_cost",
    "same_station_groups_cost",
    "station_capacity_cost",
    "task_precedence_cost",
    "task_station_bounds_cost",
    "used_stations_cost",
    "workload_imbalance_cost",
]

different_station_pairs_cost = DifferentStationPairsCost()
disruption_cost = DisruptionCost()
fixed_task_stations_cost = FixedTaskStationsCost()
forbidden_task_stations_cost = ForbiddenTaskStationsCost()
max_stations_cost = MaxStationsCost()
same_station_groups_cost = SameStationGroupsCost()
station_capacity_cost = StationCapacityCost()
task_precedence_cost = TaskPrecedenceCost()
task_station_bounds_cost = TaskStationBoundsCost()
used_stations_cost = UsedStationsCost()
workload_imbalance_cost = WorkloadImbalanceCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
