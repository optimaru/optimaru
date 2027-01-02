"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `mnt.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.maintenance_scheduling as mnt
    from optimaru.maintenance_scheduling.constraints import (
        CrewConflictCost, TagConflictCost, get_constraints,
    )

    mnt.solve(schedule, constraints=get_constraints())          # the defaults
    mnt.solve(schedule, constraints=[                           # picked
        CrewConflictCost(), TagConflictCost(weight=10_000),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`mnt.constraint_info()` reports the defaults. The levels are hard and soft (no medium). The four date
constraints have one cost per (start date, crew) cell, the two conflict constraints one total. With an offset,
``clip=False`` is refused on hard; on soft it also shapes the empty cells.

The same constraint may be picked several times, each with its own knobs, and the picks add up. A tag conflict
at 1000 per day, plus 100 times the square of the days beyond ten::

    mnt.solve(schedule, constraints=[
        *get_constraints(),
        TagConflictCost(weight=100, exponent=2, offset=10),
    ])

``mnt.constraint_costs(schedule, picks)`` keys the second pick ``"tag_conflict_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``min_start_date_cost`` is ``MinStartDateCost()``), one per file of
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

    A constraint named several times is scored once per pick. An empty list raises ValueError::

        get_constraints([CrewConflictCost(), TagConflictCost(weight=10_000)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `mnt.constraint_costs(schedule)` returns. Fetch it once and rescore it with other
    weights::

        raw = mnt.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [CrewConflictCost(), TagConflictCost(weight=10_000)])
        score(raw, [TagConflictCost(), TagConflictCost(exponent=2, offset=10)])

    The result equals the engine's: each (start date, crew) cell or total contributes ``weight * shape(cost,
    exponent, offset, clip)``, hard contributions rounded per unit. Only the listed constraints are scored (None
    = the defaults). Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
