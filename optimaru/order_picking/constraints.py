"""Constraint assembly specs — an API for picking the cost function declaratively.

`op.solve(solution)` scores all four constraints at the default weights. This module is how to
score something else: pick constraints, change weights, change levels, shape the cost, and pass
the list to `solve(solution, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.order_picking as op
    from optimaru.order_picking.constraints import (
        DistanceFromLastPickTaskToPathOriginCost, DistanceFromPreviousPickTaskCost,
        OrderSplitByTrolleyCost, TrolleyCapacityCost, get_constraints,
    )

    op.solve(solution, constraints=get_constraints())           # the defaults as-is
    op.solve(solution, constraints=[                            # picked
        TrolleyCapacityCost(), OrderSplitByTrolleyCost(weight=100),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``trolley_capacity_cost``
is ``TrolleyCapacityCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (OrderSplitByTrolleyCost 1000, the other three 1);
               ``op.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping per trolley: ``weight * sign(c) *
               |c| ** exponent``. 2.0 = squared, so concentrated violations grow
               much costlier.
- ``offset``   (keyword) shifts that shaping per trolley; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a trolley below the offset — an empty
               one (cost 0) included — lowers the penalty. With an offset it is
               refused on hard (``TrolleyCapacityCost`` by default), because
               hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. The walk plus the square of every meter beyond
100 m per trolley::

    op.solve(solution, constraints=[
        TrolleyCapacityCost(),
        DistanceFromPreviousPickTaskCost(),
        DistanceFromPreviousPickTaskCost(weight=0.1, exponent=2, offset=100),
        DistanceFromLastPickTaskToPathOriginCost(),
        OrderSplitByTrolleyCost(),
    ])

``op.constraint_costs(solution, picks)`` keys the second pick
``"distance_from_previous_pick_task_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``TrolleyCapacityCost`` -> ``trolley_capacity_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`op.list_constraints()`. Module-level instance names use the same snake_case,
so they match the strings `list_constraints()` prints.

One knob does not apply to a solve with picks: `parallel_solver_count` (a caller-owned
calculator cannot be cloned into workers). `custom_moves.order_consolidate` applies when at
least one of the four built-in constraints is picked: the move reads the table they share.
It only proposes merges that keep every trolley within its buckets, whatever the picks say of
`trolley_capacity_cost`.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import ListDisruption as ListDisruption
from .._constraint import enterprise_constraints as _enterprise_constraints

# The spec classes, one per file, in definition order: the order of the reference docs.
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


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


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
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all four default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([TrolleyCapacityCost(), OrderSplitByTrolleyCost(weight=100)])

    Same contract as the C++ applyConstraints: an empty list is an error (a
    filter that came out empty must not silently flip to "score everything");
    a constraint named several times is scored once per pick, each with its
    own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `op.constraint_costs(solution)` returns: per constraint, the
    **raw** cost of each trolley (before weight, exponent, offset and level
    rounding). Fetch it once and rescore with different weights without re-solving::

        raw = op.constraint_costs(solution)
        score(raw)                     # default set
        score(raw, [TrolleyCapacityCost(), OrderSplitByTrolleyCost(weight=100)])
        score(raw, [OrderSplitByTrolleyCost(), OrderSplitByTrolleyCost(weight=500, offset=2)])

    No solver and no search are involved. The arithmetic matches the engine —
    each trolley contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per unit** before summing (the same order as
    the engine's applyRaw; rounding the total afterwards gives different values).
    A second pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
