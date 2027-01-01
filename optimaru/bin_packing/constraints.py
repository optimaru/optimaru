"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `bp.solve(problem)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.bin_packing as bp
    from optimaru.bin_packing.constraints import BinCapacityCost, UsedBinsCost, get_constraints

    bp.solve(problem, constraints=get_constraints())                              # the defaults
    bp.solve(problem, constraints=[BinCapacityCost(), UsedBinsCost(weight=10)])   # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`bp.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a bin, an empty
one too; UsedBinsCost has one total, the number of bins.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Every bin costs
1, each one beyond the tenth 100 more::

    bp.solve(problem, constraints=[
        *get_constraints(),
        UsedBinsCost(weight=100, offset=10),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``bin_capacity_cost`` is ``BinCapacityCost()``), one per file of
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

        get_constraints([BinCapacityCost(), ColorConflictCost(), ItemConflictCost(), UsedBinsCost(weight=10)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `bp.constraint_costs(problem)` returns. Fetch it once and rescore it with other weights::

        raw = bp.constraint_costs(problem)
        score(raw)                                    # default set
        score(raw, [BinCapacityCost(), UsedBinsCost(weight=10)])
        score(raw, [UsedBinsCost(), UsedBinsCost(weight=100, offset=10)])

    The result equals the engine's: each bin contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per bin. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
