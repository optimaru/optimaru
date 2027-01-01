"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `max_cut.solve(problem)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    from optimaru import max_cut
    from optimaru.max_cut.constraints import (
        CutWeightCost, PartitionImbalanceCost, PartitionSizeBoundsCost, get_constraints,
    )

    picks = [
        PartitionImbalanceCost(weight=2) if spec.name == "partition_imbalance_cost" else spec
        for spec in get_constraints()
    ]
    problem = max_cut.solve(problem, constraints=picks)                     # one default changed
    problem = max_cut.solve(problem, constraints=[PartitionSizeBoundsCost(), CutWeightCost()])   # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`max_cut.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a side;
PartitionImbalanceCost and CutWeightCost have one total. CutWeightCost is a reward (raw cost ``-cut``):
``level="hard"`` raises ValueError, a threshold offset rewards only the cut beyond it, and with ``clip=False``
the offset is added to the reward.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The imbalance
plus 5 times its square beyond 2 vertices::

    problem = max_cut.solve(problem, constraints=[
        *(spec for spec in get_constraints() if spec.name != "partition_imbalance_cost"),
        PartitionImbalanceCost(weight=1),
        PartitionImbalanceCost(weight=5, exponent=2, offset=2),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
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
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. To change one default::

        picks = [
            PartitionImbalanceCost(weight=2) if spec.name == "partition_imbalance_cost" else spec
            for spec in get_constraints()
        ]
        get_constraints(picks)
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `max_cut.constraint_costs(problem)` returns. Fetch it once and rescore it with other
    weights::

        raw = max_cut.constraint_costs(problem)
        score(raw)                                              # default set
        score(raw, [PartitionSizeBoundsCost(), PartitionImbalanceCost(weight=2), CutWeightCost()])
        score(raw, [CutWeightCost(), CutWeightCost(weight=0.5, offset=10)])

    The result equals the engine's: each side (or total) contributes ``weight * shape(cost, exponent, offset,
    clip)``, hard contributions rounded per side. Only the listed constraints are scored (None = the defaults).
    Unknown names, ``level="medium"`` and ``level="hard"`` on ``cut_weight_cost`` raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
