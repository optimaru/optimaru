"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`fl.solve(problem)`) enables all three constraints at their default
weights. This module is the alternative path next to it: pick constraints, change
weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.facility_location as fl
    from optimaru.facility_location.constraints import (
        DistanceFromFacilityCost, FacilityCapacityCost, FacilitySetupCost, get_constraints,
    )

    fl.solve(problem, constraints=get_constraints())               # the defaults as-is
    fl.solve(problem, constraints=[                                 # picked
        FacilityCapacityCost(), DistanceFromFacilityCost(weight=10),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``facility_capacity_cost``
is ``FacilityCapacityCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (FacilityCapacityCost 1, FacilitySetupCost 2,
               DistanceFromFacilityCost 6). The problem
               carries no weights; ``fl.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level.
- ``exponent`` sign-preserving power shaping per facility: ``weight * sign(c) *
               |c| ** exponent``. 2.0 = squared, so concentrated violations grow
               much costlier.
- ``offset``   (keyword) shifts that shaping per facility; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a facility below the offset — an unused
               one (cost 0) included — lowers the penalty. With an offset it is
               refused on hard (``FacilityCapacityCost`` by default), because
               hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. Distance plus its square beyond 500 m per
facility::

    fl.solve(problem, constraints=[
        FacilityCapacityCost(),
        FacilitySetupCost(),
        DistanceFromFacilityCost(),
        DistanceFromFacilityCost(weight=0.01, exponent=2, offset=500),
    ])

``fl.constraint_costs(problem, picks)`` keys the second pick
``"distance_from_facility_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``FacilityCapacityCost`` -> ``facility_capacity_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`fl.list_constraints()`.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import enterprise_constraints as _enterprise_constraints

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.facility_capacity_cost import FacilityCapacityCost
from ._constraints.facility_setup_cost import FacilitySetupCost
from ._constraints.distance_from_facility_cost import DistanceFromFacilityCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.max_open_facilities_cost import MaxOpenFacilitiesCost
from ._constraints.max_service_distance_cost import MaxServiceDistanceCost
from ._constraints.facility_utilization_balance_cost import FacilityUtilizationBalanceCost
from ._constraints.required_facility_cost import RequiredFacilityCost
from ._constraints.min_open_facilities_cost import MinOpenFacilitiesCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "Constraint",
    "DisruptionCost",
    "DistanceFromFacilityCost",
    "FacilityCapacityCost",
    "FacilitySetupCost",
    "FacilityUtilizationBalanceCost",
    "Level",
    "MaxOpenFacilitiesCost",
    "MaxServiceDistanceCost",
    "MinOpenFacilitiesCost",
    "RequiredFacilityCost",
    "Score",
    "disruption_cost",
    "distance_from_facility_cost",
    "enterprise_constraints",
    "facility_capacity_cost",
    "facility_setup_cost",
    "facility_utilization_balance_cost",
    "get_constraints",
    "max_open_facilities_cost",
    "max_service_distance_cost",
    "min_open_facilities_cost",
    "required_facility_cost",
    "score",
]


#: Ready-made default instances (``facility_capacity_cost`` is ``FacilityCapacityCost()``).
facility_capacity_cost = FacilityCapacityCost()
facility_setup_cost = FacilitySetupCost()
distance_from_facility_cost = DistanceFromFacilityCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (facility_capacity_cost, facility_setup_cost, distance_from_facility_cost)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


max_open_facilities_cost = MaxOpenFacilitiesCost()
max_service_distance_cost = MaxServiceDistanceCost()
facility_utilization_balance_cost = FacilityUtilizationBalanceCost()
required_facility_cost = RequiredFacilityCost()
min_open_facilities_cost = MinOpenFacilitiesCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all three default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored. To change just one default, include the remaining defaults unchanged::

        get_constraints([FacilityCapacityCost(), FacilitySetupCost(), DistanceFromFacilityCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `fl.constraint_costs(problem)` returns: per constraint, the
    **raw** cost of each facility (before weight, exponent, offset and level rounding).
    Fetch it once and rescore with different weights without re-solving::

        raw = fl.constraint_costs(problem)
        score(raw)                                    # default set
        score(raw, [FacilityCapacityCost(), DistanceFromFacilityCost(weight=10)])
        score(raw, [DistanceFromFacilityCost(), DistanceFromFacilityCost(exponent=2, offset=500)])

    No solver and no search are involved. The arithmetic matches the engine —
    each facility contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per facility** before summing (the same order
    as the engine; rounding the total afterwards gives different values). A second
    pick of a constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
