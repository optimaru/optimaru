"""Every constraint of `optimaru.max_cut`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.cut_weight_cost import CutWeightCost
from ._constraints.different_partition_pairs_cost import DifferentPartitionPairsCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.fixed_partition_cost import FixedPartitionCost
from ._constraints.partition_imbalance_cost import PartitionImbalanceCost
from ._constraints.partition_size_bounds_cost import PartitionSizeBoundsCost
from ._constraints.same_partition_pairs_cost import SamePartitionPairsCost

__all__ = [
    "CutWeightCost",
    "DifferentPartitionPairsCost",
    "DisruptionCost",
    "FixedPartitionCost",
    "PartitionImbalanceCost",
    "PartitionSizeBoundsCost",
    "SamePartitionPairsCost",
    "cut_weight_cost",
    "different_partition_pairs_cost",
    "disruption_cost",
    "fixed_partition_cost",
    "partition_imbalance_cost",
    "partition_size_bounds_cost",
    "same_partition_pairs_cost",
]

cut_weight_cost = CutWeightCost()
different_partition_pairs_cost = DifferentPartitionPairsCost()
disruption_cost = DisruptionCost()
fixed_partition_cost = FixedPartitionCost()
partition_imbalance_cost = PartitionImbalanceCost()
partition_size_bounds_cost = PartitionSizeBoundsCost()
same_partition_pairs_cost = SamePartitionPairsCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
