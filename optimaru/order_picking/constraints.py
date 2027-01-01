"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `op.solve(solution)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.order_picking as op
    from optimaru.order_picking.constraints import (
        DistanceFromLastPickTaskToPathOriginCost, DistanceFromPreviousPickTaskCost,
        OrderSplitByTrolleyCost, TrolleyCapacityCost, get_constraints,
    )

    picks = [
        OrderSplitByTrolleyCost(weight=100) if spec.name == "order_split_by_trolley_cost" else spec
        for spec in get_constraints()
    ]
    op.solve(solution, constraints=picks)                       # one default changed
    op.solve(solution, constraints=[                            # picked
        TrolleyCapacityCost(), OrderSplitByTrolleyCost(),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`op.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a trolley, an
empty one included.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The walk plus
the square of every meter beyond 100 m per trolley::

    op.solve(solution, constraints=[
        TrolleyCapacityCost(),
        DistanceFromPreviousPickTaskCost(),
        DistanceFromPreviousPickTaskCost(weight=0.1, exponent=2, offset=100),
        DistanceFromLastPickTaskToPathOriginCost(),
        OrderSplitByTrolleyCost(),
    ])

`custom_moves.order_consolidate` needs at least one of the four default constraints among the picks, because it
reads the table they share. It moves whole orders only to trolleys with enough buckets, also without
`trolley_capacity_cost`.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import ListDisruption as ListDisruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.trolley_capacity_cost import TrolleyCapacityCost
from ._constraints.distance_from_previous_pick_task_cost import DistanceFromPreviousPickTaskCost
from ._constraints.distance_from_last_pick_task_to_path_origin_cost import DistanceFromLastPickTaskToPathOriginCost
from ._constraints.order_split_by_trolley_cost import OrderSplitByTrolleyCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.priority_order_cost import PriorityOrderCost
from ._constraints.trolley_workload_balance_cost import TrolleyWorkloadBalanceCost
from ._constraints.max_trolley_distance_cost import MaxTrolleyDistanceCost
from ._constraints.pick_zone_cost import PickZoneCost
from ._constraints.max_orders_per_trolley_cost import MaxOrdersPerTrolleyCost
from ._constraints.trolley_weight_cost import TrolleyWeightCost
from ._constraints.max_picks_per_trolley_cost import MaxPicksPerTrolleyCost
from ._constraints.trolley_mixing_cost import TrolleyMixingCost
from ._constraints.pick_precedence_cost import PickPrecedenceCost
from ._constraints.max_trolley_duration_cost import MaxTrolleyDurationCost
from ._constraints.min_trolley_load_cost import MinTrolleyLoadCost
from ._constraints.order_deadline_cost import OrderDeadlineCost
from ._constraints.order_completion_time_cost import OrderCompletionTimeCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "Constraint",
    "DisruptionCost",
    "DistanceFromLastPickTaskToPathOriginCost",
    "DistanceFromPreviousPickTaskCost",
    "Level",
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
    "Score",
    "TrolleyCapacityCost",
    "TrolleyMixingCost",
    "TrolleyWeightCost",
    "TrolleyWorkloadBalanceCost",
    "disruption_cost",
    "distance_from_last_pick_task_to_path_origin_cost",
    "distance_from_previous_pick_task_cost",
    "enterprise_constraints",
    "get_constraints",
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
    "score",
    "trolley_capacity_cost",
    "trolley_mixing_cost",
    "trolley_weight_cost",
    "trolley_workload_balance_cost",
]


#: Ready-made default instances (``trolley_capacity_cost`` is ``TrolleyCapacityCost()``).
trolley_capacity_cost = TrolleyCapacityCost()
distance_from_previous_pick_task_cost = DistanceFromPreviousPickTaskCost()
distance_from_last_pick_task_to_path_origin_cost = DistanceFromLastPickTaskToPathOriginCost()
order_split_by_trolley_cost = OrderSplitByTrolleyCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    trolley_capacity_cost,
    distance_from_previous_pick_task_cost,
    distance_from_last_pick_task_to_path_origin_cost,
    order_split_by_trolley_cost,
)


# The Enterprise edition's constraints, solved on the optimaru API. This engine checks their parameters and
# raises optimaru.EnterpriseOnlyError when asked to score one.


priority_order_cost = PriorityOrderCost()
trolley_workload_balance_cost = TrolleyWorkloadBalanceCost()
max_trolley_distance_cost = MaxTrolleyDistanceCost()
pick_zone_cost = PickZoneCost()
max_orders_per_trolley_cost = MaxOrdersPerTrolleyCost()
trolley_weight_cost = TrolleyWeightCost()
max_picks_per_trolley_cost = MaxPicksPerTrolleyCost()
trolley_mixing_cost = TrolleyMixingCost()
pick_precedence_cost = PickPrecedenceCost()
max_trolley_duration_cost = MaxTrolleyDurationCost()
min_trolley_load_cost = MinTrolleyLoadCost()
order_deadline_cost = OrderDeadlineCost()
order_completion_time_cost = OrderCompletionTimeCost()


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

        get_constraints([TrolleyCapacityCost(), OrderSplitByTrolleyCost(weight=100)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `op.constraint_costs(solution)` returns. Fetch it once and rescore it with other weights::

        raw = op.constraint_costs(solution)
        score(raw)                     # default set
        score(raw, [TrolleyCapacityCost(), OrderSplitByTrolleyCost(weight=100)])
        score(raw, [OrderSplitByTrolleyCost(), OrderSplitByTrolleyCost(weight=500, offset=2)])

    The result equals the engine's: each trolley contributes ``weight * shape(cost, exponent, offset, clip)``,
    hard contributions rounded per trolley. Only the listed constraints are scored (None = the defaults).
    Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
