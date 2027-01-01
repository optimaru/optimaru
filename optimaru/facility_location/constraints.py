"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `fl.solve(problem)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.facility_location as fl
    from optimaru.facility_location.constraints import (
        DistanceFromFacilityCost, FacilityCapacityCost, FacilitySetupCost, get_constraints,
    )

    fl.solve(problem, constraints=get_constraints())               # the defaults
    fl.solve(problem, constraints=[                                 # picked
        FacilityCapacityCost(), DistanceFromFacilityCost(weight=10),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`fl.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a facility, an
unused one too.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Distance plus
its square beyond 500 m per facility::

    fl.solve(problem, constraints=[
        FacilityCapacityCost(),
        FacilitySetupCost(),
        DistanceFromFacilityCost(),
        DistanceFromFacilityCost(weight=0.01, exponent=2, offset=500),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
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


# The Enterprise edition's constraints, solved on the optimaru API. This engine checks their parameters and
# raises optimaru.EnterpriseOnlyError when asked to score one.


max_open_facilities_cost = MaxOpenFacilitiesCost()
max_service_distance_cost = MaxServiceDistanceCost()
facility_utilization_balance_cost = FacilityUtilizationBalanceCost()
required_facility_cost = RequiredFacilityCost()
min_open_facilities_cost = MinOpenFacilitiesCost()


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

        get_constraints([FacilityCapacityCost(), FacilitySetupCost(), DistanceFromFacilityCost(weight=10)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `fl.constraint_costs(problem)` returns. Fetch it once and rescore it with other weights::

        raw = fl.constraint_costs(problem)
        score(raw)                                    # default set
        score(raw, [FacilityCapacityCost(), DistanceFromFacilityCost(weight=10)])
        score(raw, [DistanceFromFacilityCost(), DistanceFromFacilityCost(exponent=2, offset=500)])

    The result equals the engine's: each facility contributes ``weight * shape(cost, exponent, offset, clip)``,
    hard contributions rounded per facility. Only the listed constraints are scored (None = the defaults).
    Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
