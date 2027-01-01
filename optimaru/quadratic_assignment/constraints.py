"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `quadratic_assignment.solve(problem)` scores every default constraint at its default
weight. With a list, only the listed constraints are scored::

    import optimaru.quadratic_assignment as qap
    from optimaru.quadratic_assignment.constraints import (
        FlowDistanceCost, PinnedAssignmentsCost, get_constraints,
    )

    picks = [
        FlowDistanceCost(weight=2) if spec.name == "flow_distance_cost" else spec
        for spec in get_constraints()
    ]
    problem = qap.solve(problem, constraints=picks)                     # one default changed
    problem = qap.solve(problem, constraints=[PinnedAssignmentsCost(), FlowDistanceCost()])   # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`quadratic_assignment.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit
is a location; AssignmentCost and FlowDistanceCost have one total. The other three evaluate only their own
locations (the fixed ones, those in a forbidden row, those with a capacity), so with ``clip=False`` only these
pay the offset.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The flow cost
plus 10 times what exceeds a budget of 1000::

    problem = qap.solve(problem, constraints=[
        *(spec for spec in get_constraints() if spec.name != "flow_distance_cost"),
        FlowDistanceCost(),
        FlowDistanceCost(weight=10, offset=1000),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.pinned_assignments_cost import PinnedAssignmentsCost
from ._constraints.forbidden_assignments_cost import ForbiddenAssignmentsCost
from ._constraints.location_capacity_cost import LocationCapacityCost
from ._constraints.assignment_cost import AssignmentCost
from ._constraints.flow_distance_cost import FlowDistanceCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AssignmentCost",
    "Constraint",
    "DisruptionCost",
    "FlowDistanceCost",
    "ForbiddenAssignmentsCost",
    "Level",
    "LocationCapacityCost",
    "PinnedAssignmentsCost",
    "Score",
    "assignment_cost",
    "disruption_cost",
    "flow_distance_cost",
    "forbidden_assignments_cost",
    "get_constraints",
    "location_capacity_cost",
    "pinned_assignments_cost",
    "score",
]


#: Ready-made default instances (``flow_distance_cost`` is ``FlowDistanceCost()``).
pinned_assignments_cost = PinnedAssignmentsCost()
forbidden_assignments_cost = ForbiddenAssignmentsCost()
location_capacity_cost = LocationCapacityCost()
assignment_cost = AssignmentCost()
flow_distance_cost = FlowDistanceCost()

#: Not a default: it needs a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    pinned_assignments_cost,
    forbidden_assignments_cost,
    location_capacity_cost,
    assignment_cost,
    flow_distance_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The constraints to solve with: the list given, or the defaults.

    Only the listed ones are scored, one named several times once per pick. An empty list raises ValueError. To
    change one default::

        picks = [
            FlowDistanceCost(weight=2) if spec.name == "flow_distance_cost" else spec
            for spec in get_constraints()
        ]
        get_constraints(picks)
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `quadratic_assignment.constraint_costs(problem)` returns. Fetch it once and rescore it
    with other weights::

        raw = quadratic_assignment.constraint_costs(problem)
        score(raw)                                               # default set
        score(raw, [PinnedAssignmentsCost(), FlowDistanceCost(weight=2)])
        score(raw, [FlowDistanceCost(), FlowDistanceCost(weight=10, offset=1000)])

    The result equals the engine's: each evaluated location (or total) contributes ``weight * shape(cost,
    exponent, offset, clip)``, hard contributions rounded per location. Only the listed constraints are scored
    (None = the defaults). Unknown names and ``level="medium"`` raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
