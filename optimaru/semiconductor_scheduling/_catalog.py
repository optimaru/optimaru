"""Every constraint of `optimaru.semiconductor_scheduling`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.auxiliary_resource_capacity_cost import AuxiliaryResourceCapacityCost
from ._constraints.auxiliary_resource_unavailability_cost import AuxiliaryResourceUnavailabilityCost
from ._constraints.batch_capacity_cost import BatchCapacityCost
from ._constraints.batch_family_conflict_cost import BatchFamilyConflictCost
from ._constraints.cycle_time_cost import CycleTimeCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.lot_route_precedence_cost import LotRoutePrecedenceCost
from ._constraints.machine_capacity_cost import MachineCapacityCost
from ._constraints.machine_eligibility_cost import MachineEligibilityCost
from ._constraints.machine_load_imbalance_cost import MachineLoadImbalanceCost
from ._constraints.machine_preference_cost import MachinePreferenceCost
from ._constraints.machine_unavailability_cost import MachineUnavailabilityCost
from ._constraints.makespan_cost import MakespanCost
from ._constraints.max_cycle_time_cost import MaxCycleTimeCost
from ._constraints.max_queue_time_cost import MaxQueueTimeCost
from ._constraints.min_batch_size_cost import MinBatchSizeCost
from ._constraints.min_queue_time_cost import MinQueueTimeCost
from ._constraints.missing_setup_time_cost import MissingSetupTimeCost
from ._constraints.missing_transport_time_cost import MissingTransportTimeCost
from ._constraints.pinned_assignments_cost import PinnedAssignmentsCost
from ._constraints.weighted_tardiness_cost import WeightedTardinessCost

__all__ = [
    "AuxiliaryResourceCapacityCost",
    "AuxiliaryResourceUnavailabilityCost",
    "BatchCapacityCost",
    "BatchFamilyConflictCost",
    "CycleTimeCost",
    "DisruptionCost",
    "LotRoutePrecedenceCost",
    "MachineCapacityCost",
    "MachineEligibilityCost",
    "MachineLoadImbalanceCost",
    "MachinePreferenceCost",
    "MachineUnavailabilityCost",
    "MakespanCost",
    "MaxCycleTimeCost",
    "MaxQueueTimeCost",
    "MinBatchSizeCost",
    "MinQueueTimeCost",
    "MissingSetupTimeCost",
    "MissingTransportTimeCost",
    "PinnedAssignmentsCost",
    "WeightedTardinessCost",
    "auxiliary_resource_capacity_cost",
    "auxiliary_resource_unavailability_cost",
    "batch_capacity_cost",
    "batch_family_conflict_cost",
    "cycle_time_cost",
    "disruption_cost",
    "lot_route_precedence_cost",
    "machine_capacity_cost",
    "machine_eligibility_cost",
    "machine_load_imbalance_cost",
    "machine_preference_cost",
    "machine_unavailability_cost",
    "makespan_cost",
    "max_cycle_time_cost",
    "max_queue_time_cost",
    "min_batch_size_cost",
    "min_queue_time_cost",
    "missing_setup_time_cost",
    "missing_transport_time_cost",
    "pinned_assignments_cost",
    "weighted_tardiness_cost",
]

auxiliary_resource_capacity_cost = AuxiliaryResourceCapacityCost()
auxiliary_resource_unavailability_cost = AuxiliaryResourceUnavailabilityCost()
batch_capacity_cost = BatchCapacityCost()
batch_family_conflict_cost = BatchFamilyConflictCost()
cycle_time_cost = CycleTimeCost()
disruption_cost = DisruptionCost()
lot_route_precedence_cost = LotRoutePrecedenceCost()
machine_capacity_cost = MachineCapacityCost()
machine_eligibility_cost = MachineEligibilityCost()
machine_load_imbalance_cost = MachineLoadImbalanceCost()
machine_preference_cost = MachinePreferenceCost()
machine_unavailability_cost = MachineUnavailabilityCost()
makespan_cost = MakespanCost()
max_cycle_time_cost = MaxCycleTimeCost()
max_queue_time_cost = MaxQueueTimeCost()
min_batch_size_cost = MinBatchSizeCost()
min_queue_time_cost = MinQueueTimeCost()
missing_setup_time_cost = MissingSetupTimeCost()
missing_transport_time_cost = MissingTransportTimeCost()
pinned_assignments_cost = PinnedAssignmentsCost()
weighted_tardiness_cost = WeightedTardinessCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
