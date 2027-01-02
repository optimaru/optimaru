"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `ba.solve(plan)` scores every default constraint at its default weight. With a list,
only the listed constraints are scored::

    import optimaru.bed_allocation as ba
    from optimaru.bed_allocation.constraints import (
        BedConflictCost, DepartmentSpecialtyCost, UnassignedStaysCost, get_constraints,
    )

    ba.solve(plan, constraints=get_constraints())              # the defaults
    ba.solve(plan, constraints=[                                # picked
        BedConflictCost(), UnassignedStaysCost(), DepartmentSpecialtyCost(weight=40),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`ba.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a weight is in units of
the level in effect. A unit is a bed; UnassignedStaysCost evaluates only "no bed", MixedGenderRoomCost has one
total. With ``clip=False`` an empty bed is charged too, and an offset is refused on hard, because hard 0 must
mean no violation.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The unassigned
nights, plus the square of those beyond 10::

    ba.solve(plan, constraints=[
        *get_constraints(),
        UnassignedStaysCost(exponent=2, offset=10),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``bed_conflict_cost`` is ``BedConflictCost()``), one per file of
# _constraints/. scripts/catalog.py writes the list.
from . import _catalog
from ._catalog import *  # noqa: F403

adopt_spec_classes(globals())

__all__ = ["Constraint", "Level", "Score", "get_constraints", "score"]
__all__ += _catalog.__all__


#: In the order of `ba.list_constraints()`. disruption_cost is not a default: pick it with a reference plan.


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([BedConflictCost(), DepartmentSpecialtyCost(weight=40)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `ba.constraint_costs(plan)` returns. Fetch it once and rescore it with other weights::

        raw = ba.constraint_costs(plan)
        score(raw)                     # default set
        score(raw, [BedConflictCost(), UnassignedStaysCost(weight=3)])
        score(raw, [UnassignedStaysCost(), UnassignedStaysCost(exponent=2, offset=10)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError. It is the engine-level (hard, soft): medium is folded into soft at 10^9 per unit.
    """
    return score_costs(costs, get_constraints(constraints))
