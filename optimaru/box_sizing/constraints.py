"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `bs.solve(problem)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.box_sizing as bs
    from optimaru.box_sizing.constraints import (
        BoxTypeCost, BoxTypeLimitCost, BoxWeightCost, ParcelFitCost, VoidVolumeCost, get_constraints,
    )

    picks = [
        BoxTypeCost(weight=2_000_000) if spec.name == "box_type_cost" else spec
        for spec in get_constraints()
    ]
    solved = bs.solve(problem, constraints=picks)                     # one default changed
    solved = bs.solve(problem, constraints=[                          # picked
        ParcelFitCost(), BoxWeightCost(), VoidVolumeCost(), BoxTypeLimitCost(),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`bs.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a candidate
box; BoxTypeLimitCost and BoxTypeCost have one total. BoardAreaCost, ShippingCost and BoxTypeCost have weight 0:
they score nothing until picked with a weight.

The same constraint may be picked several times, each with its own knobs, and the picks add up.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.parcel_fit_cost import ParcelFitCost
from ._constraints.box_weight_cost import BoxWeightCost
from ._constraints.void_volume_cost import VoidVolumeCost
from ._constraints.box_cost import BoxCost
from ._constraints.board_area_cost import BoardAreaCost
from ._constraints.shipping_cost import ShippingCost
from ._constraints.box_type_limit_cost import BoxTypeLimitCost
from ._constraints.box_type_cost import BoxTypeCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.min_box_fill_cost import MinBoxFillCost
from ._constraints.allowed_box_cost import AllowedBoxCost
from ._constraints.parcel_clearance_cost import ParcelClearanceCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AllowedBoxCost",
    "BoardAreaCost",
    "BoxCost",
    "BoxTypeCost",
    "BoxTypeLimitCost",
    "BoxWeightCost",
    "Constraint",
    "DisruptionCost",
    "Level",
    "MinBoxFillCost",
    "ParcelClearanceCost",
    "ParcelFitCost",
    "Score",
    "ShippingCost",
    "VoidVolumeCost",
    "allowed_box_cost",
    "board_area_cost",
    "box_cost",
    "box_type_cost",
    "box_type_limit_cost",
    "box_weight_cost",
    "disruption_cost",
    "enterprise_constraints",
    "get_constraints",
    "min_box_fill_cost",
    "parcel_clearance_cost",
    "parcel_fit_cost",
    "score",
    "shipping_cost",
    "void_volume_cost",
]


#: Ready-made default instances (``void_volume_cost`` is ``VoidVolumeCost()``).
parcel_fit_cost = ParcelFitCost()
box_weight_cost = BoxWeightCost()
void_volume_cost = VoidVolumeCost()
box_cost = BoxCost()
board_area_cost = BoardAreaCost()
shipping_cost = ShippingCost()
box_type_limit_cost = BoxTypeLimitCost()
box_type_cost = BoxTypeCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    parcel_fit_cost,
    box_weight_cost,
    void_volume_cost,
    box_cost,
    board_area_cost,
    shipping_cost,
    box_type_limit_cost,
    box_type_cost,
)


min_box_fill_cost = MinBoxFillCost()
allowed_box_cost = AllowedBoxCost()
parcel_clearance_cost = ParcelClearanceCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case, one ready-made instance each.

    An Enterprise account solves them on the optimaru API; this engine raises `optimaru.EnterpriseOnlyError` for
    them.
    """
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. To change one default::

        [BoxCost(weight=1000) if spec.name == "box_cost" else spec for spec in get_constraints()]
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `bs.constraint_costs(problem)` returns. Fetch it once and rescore it with other weights::

        raw = bs.constraint_costs(problem)
        score(raw)                                    # default set
        score(raw, [VoidVolumeCost(), BoxTypeCost(weight=2_000_000)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
