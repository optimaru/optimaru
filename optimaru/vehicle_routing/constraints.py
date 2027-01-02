"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `vrp.solve(plan)` scores every default constraint at its default weight. With a list,
only the listed constraints are scored::

    import optimaru.vehicle_routing as vrp
    from optimaru.vehicle_routing.constraints import (
        TravelTimeCost, UnassignedVisitsCost, VehicleCapacityCost, get_constraints,
    )

    vrp.solve(plan, constraints=get_constraints())      # the defaults
    vrp.solve(plan, constraints=[                       # picked
        VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(weight=10),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`vrp.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a ``weight`` is in units
of the level in effect. A unit is a vehicle, an idle one included; UnassignedVisitsCost and VisitGroupCost have
one total. VehicleCapacitiesCost and VehicleBreakCost evaluate only the vehicles that list capacities or breaks.
A vehicle limit costs nothing while its parameter is 0. TravelDistanceCost, EnclosingCircleRadiusCost,
RouteDurationCost and LatencyCost have weight 0 by default.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Travel time,
plus the cube of every second beyond two hours of driving per vehicle::

    vrp.solve(plan, constraints=[
        VehicleCapacityCost(),
        UnassignedVisitsCost(),
        TravelTimeCost(),
        TravelTimeCost(weight=1e-9, exponent=3, offset=7200),
    ])

``vrp.constraint_costs(plan, picks)`` has the second pick under ``"travel_time_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select, with_always_on
from .._constraint import ListDisruption as ListDisruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``vehicle_capacity_cost`` is ``VehicleCapacityCost()``), one per file of
# _constraints/. scripts/catalog.py writes the list.
from . import _catalog
from ._catalog import *  # noqa: F403

adopt_spec_classes(globals())

__all__ = ["Constraint", "Level", "Score", "enterprise_constraints", "get_constraints", "score"]
__all__ += _catalog.__all__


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

        get_constraints([VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(weight=10)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `vrp.constraint_costs(plan)` returns. Fetch it once and rescore it with other weights::

        raw = vrp.constraint_costs(plan)
        score(raw)                     # default set
        score(raw, [VehicleCapacityCost(), UnassignedVisitsCost(), TravelTimeCost(weight=10)])
        score(raw, [TravelTimeCost(), TravelTimeCost(exponent=2, offset=3600)])

    The result equals the engine's: each vehicle contributes ``weight * shape(cost, exponent, offset, clip)``,
    hard contributions rounded per unit. Only the listed constraints are scored (None = the defaults), plus the
    always-on ``profile_forbidden_visit_cost`` when ``costs`` has one more instance of it than the picks.
    Unknown names raise ValueError. It is the engine-level (hard, soft): medium is folded into soft at 10^9 per
    unit.
    """
    return score_costs(costs, with_always_on(get_constraints(constraints), costs, _catalog.ProfileForbiddenVisitCost))
