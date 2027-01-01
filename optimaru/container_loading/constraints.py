"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `cl.solve(problem)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.container_loading as cl
    from optimaru.container_loading.constraints import (
        ContainerWeightCost, UnplacedItemCost, UsedContainerCost, UsedLengthCost, get_constraints,
    )

    picks = [
        UsedLengthCost(weight=0.001) if spec.name == "used_length_cost" else spec
        for spec in get_constraints()
    ]
    cl.solve(problem, constraints=picks)                       # one default changed
    cl.solve(problem, constraints=[                            # picked
        UnplacedItemCost(), ContainerWeightCost(), UsedContainerCost(),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`cl.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a container, an
empty one included; `GroupSplitCost`, `IncompleteGroupCost` and `SingleContainerCost` have one total.
`UsedLengthCost`, `LoadBalanceCost` and `ShippingCost` have weight 0: they score nothing until picked with a
weight.

The same constraint may be picked several times, each with its own knobs, and the picks add up.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import ListDisruption as ListDisruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.unplaced_item_cost import UnplacedItemCost
from ._constraints.container_weight_cost import ContainerWeightCost
from ._constraints.stacking_load_cost import StackingLoadCost
from ._constraints.stacking_rule_cost import StackingRuleCost
from ._constraints.unloading_order_cost import UnloadingOrderCost
from ._constraints.stop_zone_cost import StopZoneCost
from ._constraints.balance_limit_cost import BalanceLimitCost
from ._constraints.segregation_cost import SegregationCost
from ._constraints.axle_load_cost import AxleLoadCost
from ._constraints.used_container_cost import UsedContainerCost
from ._constraints.optional_item_cost import OptionalItemCost
from ._constraints.used_length_cost import UsedLengthCost
from ._constraints.load_balance_cost import LoadBalanceCost
from ._constraints.shipping_cost import ShippingCost
from ._constraints.group_split_cost import GroupSplitCost
from ._constraints.incomplete_group_cost import IncompleteGroupCost
from ._constraints.single_container_cost import SingleContainerCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.center_of_gravity_height_cost import CenterOfGravityHeightCost
from ._constraints.heavy_on_top_cost import HeavyOnTopCost
from ._constraints.preferred_orientation_cost import PreferredOrientationCost
from ._constraints.group_contiguity_cost import GroupContiguityCost
from ._constraints.group_mixing_cost import GroupMixingCost
from ._constraints.max_containers_cost import MaxContainersCost
from ._constraints.used_height_cost import UsedHeightCost
from ._constraints.mixed_support_cost import MixedSupportCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AxleLoadCost",
    "BalanceLimitCost",
    "CenterOfGravityHeightCost",
    "Constraint",
    "ContainerWeightCost",
    "DisruptionCost",
    "GroupContiguityCost",
    "GroupMixingCost",
    "GroupSplitCost",
    "HeavyOnTopCost",
    "IncompleteGroupCost",
    "Level",
    "LoadBalanceCost",
    "MaxContainersCost",
    "MixedSupportCost",
    "OptionalItemCost",
    "PreferredOrientationCost",
    "Score",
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
    "enterprise_constraints",
    "get_constraints",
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
    "score",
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


#: Ready-made default instances (``unplaced_item_cost`` is ``UnplacedItemCost()``).
unplaced_item_cost = UnplacedItemCost()
container_weight_cost = ContainerWeightCost()
stacking_load_cost = StackingLoadCost()
stacking_rule_cost = StackingRuleCost()
unloading_order_cost = UnloadingOrderCost()
stop_zone_cost = StopZoneCost()
balance_limit_cost = BalanceLimitCost()
segregation_cost = SegregationCost()
axle_load_cost = AxleLoadCost()
used_container_cost = UsedContainerCost()
optional_item_cost = OptionalItemCost()
used_length_cost = UsedLengthCost()
load_balance_cost = LoadBalanceCost()
shipping_cost = ShippingCost()
group_split_cost = GroupSplitCost()
incomplete_group_cost = IncompleteGroupCost()
single_container_cost = SingleContainerCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    unplaced_item_cost,
    container_weight_cost,
    stacking_load_cost,
    stacking_rule_cost,
    unloading_order_cost,
    stop_zone_cost,
    balance_limit_cost,
    segregation_cost,
    axle_load_cost,
    used_container_cost,
    optional_item_cost,
    used_length_cost,
    load_balance_cost,
    shipping_cost,
    group_split_cost,
    incomplete_group_cost,
    single_container_cost,
)


# The Enterprise edition's constraints, solved on the optimaru API. This engine checks their parameters and
# raises optimaru.EnterpriseOnlyError when asked to score one.


center_of_gravity_height_cost = CenterOfGravityHeightCost()
heavy_on_top_cost = HeavyOnTopCost()
preferred_orientation_cost = PreferredOrientationCost()
group_contiguity_cost = GroupContiguityCost()
group_mixing_cost = GroupMixingCost()
max_containers_cost = MaxContainersCost()
used_height_cost = UsedHeightCost()
mixed_support_cost = MixedSupportCost()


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

        get_constraints([UnplacedItemCost(), UsedContainerCost(weight=10)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `cl.constraint_costs(problem)` returns. Fetch it once and rescore it with other weights::

        raw = cl.constraint_costs(problem)
        score(raw)                     # default set
        score(raw, [UnplacedItemCost(), UsedContainerCost(weight=10)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
