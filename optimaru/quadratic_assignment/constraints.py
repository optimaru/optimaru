"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`quadratic_assignment.solve(problem)`) scores every default
constraint at its default weight. This module is the alternative path next to
it: pick constraints, change weights, change levels, shape the cost, and pass the
list to `solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.quadratic_assignment as qap
    from optimaru.quadratic_assignment.constraints import (
        FlowDistanceCost, PinnedAssignmentsCost, get_constraints,
    )

    problem = qap.solve(problem, constraints=get_constraints())                        # defaults as-is
    picks = [
        FlowDistanceCost(weight=2) if spec.name == "flow_distance_cost" else spec
        for spec in get_constraints()
    ]
    problem = qap.solve(problem, constraints=picks)                     # one default changed
    problem = qap.solve(problem, constraints=[PinnedAssignmentsCost(), FlowDistanceCost()])   # picked

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``flow_distance_cost``
is ``FlowDistanceCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1 for every quadratic-assignment constraint). The problem
               carries no weights; ``quadratic_assignment.constraint_info()``
               reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping ``weight * sign(c) * |c| ** exponent``:
               per location for the three side constraints (pinned, forbidden,
               capacity), on the single total for ``AssignmentCost`` and
               ``FlowDistanceCost``.
- ``offset``   (keyword) shifts that shaping, per location or on the total;
               0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a location (or total) below the offset — a
               raw 0 included — lowers the penalty. The three side constraints are
               scoped: they evaluate only their locations (``PinnedAssignmentsCost``
               the fixed ones, ``ForbiddenAssignmentsCost`` those named by a
               forbidden row, ``LocationCapacityCost`` those with a capacity), so a
               literal offset charges exactly those (``constraint_costs()`` reports
               them as ``"units"``). With an offset it is refused on hard (the
               three side constraints by default), because hard 0 must mean no
               violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs (its level included) and the picks add up. The flow cost plus a steep
penalty on what exceeds a budget of 1000::

    problem = qap.solve(problem, constraints=[
        *(spec for spec in get_constraints() if spec.name != "flow_distance_cost"),
        FlowDistanceCost(),
        FlowDistanceCost(weight=10, offset=1000),
    ])

``qap.constraint_costs(problem, picks)`` keys the second pick ``"flow_distance_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``PinnedAssignmentsCost`` -> ``pinned_assignments_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`quadratic_assignment.list_constraints()`.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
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

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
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
    """Return the cost function. Without arguments, every default constraint.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored. To change just one default, include the remaining defaults unchanged::

        picks = [
            FlowDistanceCost(weight=2) if spec.name == "flow_distance_cost" else spec
            for spec in get_constraints()
        ]
        get_constraints(picks)

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `quadratic_assignment.constraint_costs(problem)` returns: per
    constraint its **raw** costs (one per location for the side constraints, one
    total for the objectives), before weight, exponent, offset and level rounding.
    Fetch it once and rescore with different weights without re-solving::

        raw = quadratic_assignment.constraint_costs(problem)
        score(raw)                                               # default set
        score(raw, [PinnedAssignmentsCost(), FlowDistanceCost(weight=2)])
        score(raw, [FlowDistanceCost(), FlowDistanceCost(weight=10, offset=1000)])

    No solver and no search are involved. The arithmetic matches the engine —
    each evaluated unit (a scoped constraint's ``"units"``) contributes
    ``weight * shape(cost, exponent, offset, clip)`` and hard contributions are
    **rounded per unit** before summing (the same order as the engine; rounding the
    total afterwards gives different values for fractional hard weights). A second
    pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError, and so does
    ``level="medium"`` (no medium level here).
    """
    return score_costs(costs, get_constraints(constraints))
