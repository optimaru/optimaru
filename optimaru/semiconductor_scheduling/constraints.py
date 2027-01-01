"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `fab.solve(problem)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.semiconductor_scheduling as fab
    from optimaru.semiconductor_scheduling.constraints import (
        MachineEligibilityCost, MakespanCost, WeightedTardinessCost, get_constraints,
    )

    problem = fab.solve(problem, constraints=get_constraints())                       # the defaults
    problem = fab.solve(problem, constraints=[MachineEligibilityCost(), MakespanCost(),
                                              WeightedTardinessCost(weight=50)])      # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`fab.constraint_info()` reports the defaults. The levels are hard and soft (no medium). Every constraint has one
total, which the knobs shape. With an offset, ``clip=False`` is refused on hard.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The makespan
plus a steep penalty on every minute beyond 480::

    problem = fab.solve(problem, constraints=[
        *(spec for spec in get_constraints() if spec.name != "makespan_cost"),
        MakespanCost(),
        MakespanCost(weight=100, offset=480),
    ])

``fab.constraint_costs(problem, picks)`` keys the second pick ``"makespan_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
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

#: In no default set: it needs a reference plan.
disruption_cost = DisruptionCost()

# The default set, in the order of `fab.list_constraints()`.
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
    """The cost function to solve with: the default constraints, or the list given.

    A constraint named several times is scored once per pick. An empty list raises ValueError.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `fab.constraint_costs(problem)` returns. Fetch it once and rescore it with other weights::

        raw = fab.constraint_costs(problem)
        score(raw)                                              # default set
        score(raw, [MachineEligibilityCost(), WeightedTardinessCost(weight=50)])
        score(raw, [MakespanCost(), MakespanCost(weight=100, offset=480)])

    The result equals the engine's: each constraint contributes ``weight * shape(total, exponent, offset,
    clip)``, rounded when it is hard. Only the listed constraints are scored (None = the defaults). Unknown
    names and ``level="medium"`` raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
