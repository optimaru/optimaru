"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `op.solve(solution)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.order_picking as op
    from optimaru.order_picking.constraints import (
        DistanceFromLastPickTaskToPathOriginCost, DistanceFromPreviousPickTaskCost,
        OrderSplitByTrolleyCost, TrolleyCapacityCost, get_constraints,
    )

    picks = [
        OrderSplitByTrolleyCost(weight=100) if spec.name == "order_split_by_trolley_cost" else spec
        for spec in get_constraints()
    ]
    op.solve(solution, constraints=picks)                       # one default changed
    op.solve(solution, constraints=[                            # picked
        TrolleyCapacityCost(), OrderSplitByTrolleyCost(),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`op.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a trolley, an
empty one included.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The walk plus
the square of every meter beyond 100 m per trolley::

    op.solve(solution, constraints=[
        TrolleyCapacityCost(),
        DistanceFromPreviousPickTaskCost(),
        DistanceFromPreviousPickTaskCost(weight=0.1, exponent=2, offset=100),
        DistanceFromLastPickTaskToPathOriginCost(),
        OrderSplitByTrolleyCost(),
    ])

`custom_moves.order_consolidate` needs at least one of the four default constraints among the picks, because it
reads the table they share. It moves whole orders only to trolleys with enough buckets, also without
`trolley_capacity_cost`.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import ListDisruption as ListDisruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``trolley_capacity_cost`` is ``TrolleyCapacityCost()``), one per file of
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

        get_constraints([TrolleyCapacityCost(), OrderSplitByTrolleyCost(weight=100)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `op.constraint_costs(solution)` returns. Fetch it once and rescore it with other weights::

        raw = op.constraint_costs(solution)
        score(raw)                     # default set
        score(raw, [TrolleyCapacityCost(), OrderSplitByTrolleyCost(weight=100)])
        score(raw, [OrderSplitByTrolleyCost(), OrderSplitByTrolleyCost(weight=500, offset=2)])

    The result equals the engine's: each trolley contributes ``weight * shape(cost, exponent, offset, clip)``,
    hard contributions rounded per trolley. Only the listed constraints are scored (None = the defaults).
    Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
