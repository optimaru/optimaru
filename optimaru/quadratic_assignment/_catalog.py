"""Every constraint of `optimaru.quadratic_assignment`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.assignment_cost import AssignmentCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.flow_distance_cost import FlowDistanceCost
from ._constraints.forbidden_assignments_cost import ForbiddenAssignmentsCost
from ._constraints.location_capacity_cost import LocationCapacityCost
from ._constraints.pinned_assignments_cost import PinnedAssignmentsCost

__all__ = [
    "AssignmentCost",
    "DisruptionCost",
    "FlowDistanceCost",
    "ForbiddenAssignmentsCost",
    "LocationCapacityCost",
    "PinnedAssignmentsCost",
    "assignment_cost",
    "disruption_cost",
    "flow_distance_cost",
    "forbidden_assignments_cost",
    "location_capacity_cost",
    "pinned_assignments_cost",
]

assignment_cost = AssignmentCost()
disruption_cost = DisruptionCost()
flow_distance_cost = FlowDistanceCost()
forbidden_assignments_cost = ForbiddenAssignmentsCost()
location_capacity_cost = LocationCapacityCost()
pinned_assignments_cost = PinnedAssignmentsCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
