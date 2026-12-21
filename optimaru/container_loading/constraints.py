"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`cl.solve(problem)`) scores all seventeen constraints at their default
weights, three of them opt-in at weight 0. This module is how a call changes that: pick
constraints, change weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.container_loading as cl
    from optimaru.container_loading.constraints import (
        ContainerWeightCost, UnplacedItemCost, UsedContainerCost, UsedLengthCost, get_constraints,
    )

    cl.solve(problem, constraints=get_constraints())           # the defaults as-is
    cl.solve(problem, constraints=[                            # picked
        UnplacedItemCost(), ContainerWeightCost(), UsedContainerCost(), UsedLengthCost(weight=0.001),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. To keep the defaults and change one, replace it by name::

    picks = [UsedLengthCost(weight=0.001) if spec.name == "used_length_cost" else spec
             for spec in get_constraints()]

(The module also carries ready-made default instances: ``unplaced_item_cost`` is
``UnplacedItemCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1, and 0 for the three opt-in costs `UsedLengthCost`,
               `LoadBalanceCost` and `ShippingCost`); ``cl.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping per container: ``weight * sign(c) *
               |c| ** exponent``. 2.0 = squared, so concentrated violations grow
               much costlier.
- ``offset``   (keyword) shifts that shaping per container; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a container below the offset — an empty
               one (cost 0) included — lowers the penalty. With an offset it is
               refused on hard, because hard 0 must mean no violation.

`GroupSplitCost`, `IncompleteGroupCost` and `SingleContainerCost` are the global
constraints: their knobs shape the single total, not a cost per container.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. ``cl.constraint_costs(problem, picks)`` keys a
second pick ``"<name>#2"``.

Names (`name`) are the C++ component names in snake_case
(``UnplacedItemCost`` -> ``unplaced_item_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`cl.list_constraints()`. Module-level instance names use the same snake_case,
so they match the strings `list_constraints()` prints.

With a selection the solve is single-start: `run.parallel_solver_count` is ignored. The
search is the same one, the domain's moves included.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import ListDisruption as ListDisruption
from .._constraint import enterprise_constraints as _enterprise_constraints

# The spec classes, one per file, in definition order: the order of the reference docs.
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

# The default set, in list_constraints() order (the unit constraints, then the globals).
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


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


center_of_gravity_height_cost = CenterOfGravityHeightCost()
heavy_on_top_cost = HeavyOnTopCost()
preferred_orientation_cost = PreferredOrientationCost()
group_contiguity_cost = GroupContiguityCost()
group_mixing_cost = GroupMixingCost()
max_containers_cost = MaxContainersCost()
used_height_cost = UsedHeightCost()
mixed_support_cost = MixedSupportCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all seventeen default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([UnplacedItemCost(), UsedContainerCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list is an error (a
    filter that came out empty must not silently flip to "score everything");
    a constraint named several times is scored once per pick, each with its
    own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `cl.constraint_costs(problem)` returns: per constraint, the
    **raw** cost of each container (before weight, exponent, offset and level
    rounding), or the single total of `GroupSplitCost`. Fetch it once and rescore
    with different weights without re-solving::

        raw = cl.constraint_costs(problem)
        score(raw)                     # default set
        score(raw, [UnplacedItemCost(), UsedContainerCost(weight=10)])

    No solver and no search are involved. The arithmetic matches the engine —
    each container contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per unit** before summing (the same order as
    the engine's applyRaw; rounding the total afterwards gives different values).
    A second pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
