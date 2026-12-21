"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (``solve(problem)``) scores all 20 constraints at their default weights.
This module is the alternative path next to it: pick constraints, change weights, change
levels, shape the cost, and pass the list to ``solve(problem, constraints=...)`` or
``calculate_score(problem, constraints=...)``. A constraint list reads one way: one class
call per constraint::

    import optimaru.semiconductor_scheduling as fab
    from optimaru.semiconductor_scheduling.constraints import (
        MachineEligibilityCost, MakespanCost, WeightedTardinessCost, get_constraints,
    )

    problem = fab.solve(problem, constraints=get_constraints())                       # defaults as-is
    problem = fab.solve(problem, constraints=[MachineEligibilityCost(), MakespanCost(),
                                              WeightedTardinessCost(weight=50)])      # picked

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``makespan_cost`` is
``MakespanCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component default
               (every constraint 1, WeightedTardinessCost 10); ``constraint_info()``
               reports them. The problem carries no weights.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping of the constraint's TOTAL raw cost:
               ``weight * total ** exponent`` (every constraint is global, so the
               total is shaped, not each item — a lot, a pair, a window).
- ``offset``   (keyword) shifts that shaping of the total; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, total - offset) ** exponent``; ``False`` shapes
               ``total - offset`` as it is, so a total below the offset — a raw 0
               included — lowers the penalty. With an offset it is refused on
               hard (the 14 constraints that are hard by default, or a soft one
               moved to hard), because hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs (its level included) and the picks add up. The makespan plus a steep
penalty on every minute beyond 480::

    problem = fab.solve(problem, constraints=[
        *(spec for spec in get_constraints() if spec.name != "makespan_cost"),
        MakespanCost(),
        MakespanCost(weight=100, offset=480),
    ])

``fab.constraint_costs(problem, picks)`` keys the second pick ``"makespan_cost#2"``.

Names (``name``) are the C++ component names in snake_case
(``MachineEligibilityCost`` -> ``machine_eligibility_cost``); check them with
``fab.list_constraints()``.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.machine_eligibility_cost import MachineEligibilityCost
from ._constraints.lot_route_precedence_cost import LotRoutePrecedenceCost
from ._constraints.machine_capacity_cost import MachineCapacityCost
from ._constraints.batch_capacity_cost import BatchCapacityCost
from ._constraints.batch_family_conflict_cost import BatchFamilyConflictCost
from ._constraints.missing_setup_time_cost import MissingSetupTimeCost
from ._constraints.machine_unavailability_cost import MachineUnavailabilityCost
from ._constraints.max_queue_time_cost import MaxQueueTimeCost
from ._constraints.min_queue_time_cost import MinQueueTimeCost
from ._constraints.missing_transport_time_cost import MissingTransportTimeCost
from ._constraints.auxiliary_resource_capacity_cost import AuxiliaryResourceCapacityCost
from ._constraints.auxiliary_resource_unavailability_cost import AuxiliaryResourceUnavailabilityCost
from ._constraints.pinned_assignments_cost import PinnedAssignmentsCost
from ._constraints.max_cycle_time_cost import MaxCycleTimeCost
from ._constraints.machine_preference_cost import MachinePreferenceCost
from ._constraints.min_batch_size_cost import MinBatchSizeCost
from ._constraints.machine_load_imbalance_cost import MachineLoadImbalanceCost
from ._constraints.weighted_tardiness_cost import WeightedTardinessCost
from ._constraints.cycle_time_cost import CycleTimeCost
from ._constraints.makespan_cost import MakespanCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AuxiliaryResourceCapacityCost",
    "AuxiliaryResourceUnavailabilityCost",
    "BatchCapacityCost",
    "BatchFamilyConflictCost",
    "Constraint",
    "CycleTimeCost",
    "DisruptionCost",
    "Level",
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
    "Score",
    "WeightedTardinessCost",
    "auxiliary_resource_capacity_cost",
    "auxiliary_resource_unavailability_cost",
    "batch_capacity_cost",
    "batch_family_conflict_cost",
    "cycle_time_cost",
    "disruption_cost",
    "get_constraints",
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
    "score",
    "weighted_tardiness_cost",
]


#: Ready-made default instances (``makespan_cost`` is ``MakespanCost()``).
machine_eligibility_cost = MachineEligibilityCost()
lot_route_precedence_cost = LotRoutePrecedenceCost()
machine_capacity_cost = MachineCapacityCost()
batch_capacity_cost = BatchCapacityCost()
batch_family_conflict_cost = BatchFamilyConflictCost()
missing_setup_time_cost = MissingSetupTimeCost()
machine_unavailability_cost = MachineUnavailabilityCost()
max_queue_time_cost = MaxQueueTimeCost()
min_queue_time_cost = MinQueueTimeCost()
missing_transport_time_cost = MissingTransportTimeCost()
auxiliary_resource_capacity_cost = AuxiliaryResourceCapacityCost()
auxiliary_resource_unavailability_cost = AuxiliaryResourceUnavailabilityCost()
pinned_assignments_cost = PinnedAssignmentsCost()
max_cycle_time_cost = MaxCycleTimeCost()
machine_preference_cost = MachinePreferenceCost()
min_batch_size_cost = MinBatchSizeCost()
machine_load_imbalance_cost = MachineLoadImbalanceCost()
weighted_tardiness_cost = WeightedTardinessCost()
cycle_time_cost = CycleTimeCost()
makespan_cost = MakespanCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    machine_eligibility_cost,
    lot_route_precedence_cost,
    machine_capacity_cost,
    batch_capacity_cost,
    batch_family_conflict_cost,
    missing_setup_time_cost,
    machine_unavailability_cost,
    max_queue_time_cost,
    min_queue_time_cost,
    missing_transport_time_cost,
    auxiliary_resource_capacity_cost,
    auxiliary_resource_unavailability_cost,
    pinned_assignments_cost,
    max_cycle_time_cost,
    machine_preference_cost,
    min_batch_size_cost,
    machine_load_imbalance_cost,
    weighted_tardiness_cost,
    cycle_time_cost,
    makespan_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all 20 default constraints.

    When `constraints` is given, that list is used as-is — only the listed constraints are
    scored. Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is scored once
    per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what ``fab.constraint_costs(problem)`` returns: per constraint its raw
    total (one element: every constraint is global), its default weight and level. Fetch it
    once and rescore with different weights without re-solving::

        raw = fab.constraint_costs(problem)
        score(raw)                                              # default set
        score(raw, [MachineEligibilityCost(), WeightedTardinessCost(weight=50)])
        score(raw, [MakespanCost(), MakespanCost(weight=100, offset=480)])

    The arithmetic matches the engine: ``weight * shape(total, exponent, offset, clip)`` per
    constraint, hard contributions rounded per constraint (half away from zero). A second
    pick of a constraint reads the same raw total with its own knobs. Unknown names raise
    ValueError, and so does ``level="medium"`` (no medium level here).
    """
    return score_costs(costs, get_constraints(constraints))
