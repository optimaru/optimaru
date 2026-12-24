"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`bs.solve(problem)`) searches on the default assembly: the five default
constraints at their default weights (the other three, `board_area_cost`, `shipping_cost`
and `box_type_cost`, are opt-in: weight 0). This module is the alternative path next to it:
pick constraints, change weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.box_sizing as bs
    from optimaru.box_sizing.constraints import BoxTypeCost, VoidVolumeCost, get_constraints

    bs.solve(problem, constraints=get_constraints())               # the defaults as-is
    bs.solve(problem, constraints=[                                 # one default changed
        BoxTypeCost(weight=2_000_000) if spec.name == "box_type_cost" else spec
        for spec in get_constraints()
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``void_volume_cost``
is ``VoidVolumeCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1, but 0 for BoardAreaCost, ShippingCost and BoxTypeCost:
               off until picked with a weight). The problem carries no weights;
               ``bs.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| ** exponent``,
               per box for the six per-box constraints and on the one count for
               BoxTypeLimitCost and BoxTypeCost.
- ``offset``   (keyword) shifts that shaping; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is. With an offset it is refused on hard,
               because hard 0 must mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. ``bs.constraint_costs(problem, picks)`` keys the
second pick ``"void_volume_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``VoidVolumeCost`` -> ``void_volume_cost``). The core derives them mechanically, so
there is no hand-maintained alias table — check them with `bs.list_constraints()`.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import enterprise_constraints as _enterprise_constraints

# The spec classes, one per file, in definition order: the order of the reference docs.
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
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all eight constraints at their defaults
    (`board_area_cost`, `shipping_cost` and `box_type_cost` at weight 0, so five of them score).

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored. To change just one default, include the remaining defaults unchanged::

        [BoxCost(weight=1000) if spec.name == "box_cost" else spec for spec in get_constraints()]

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `bs.constraint_costs(problem)` returns: per constraint, the
    **raw** cost of each box, or the one count of the two box-type constraints (before
    weight, exponent, offset and level rounding). Fetch it once and rescore with
    different weights without re-solving::

        raw = bs.constraint_costs(problem)
        score(raw)                                    # default set
        score(raw, [VoidVolumeCost(), BoxTypeCost(weight=2_000_000)])

    No solver and no search are involved. The arithmetic matches the engine —
    each box contributes ``weight * shape(cost, exponent, offset, clip)`` and
    hard contributions are **rounded per box** before summing. A second pick of a
    constraint reads the same raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
