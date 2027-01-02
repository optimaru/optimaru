"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `pjs.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.project_job_scheduling as pjs
    from optimaru.project_job_scheduling.constraints import (
        MakespanCost, ProjectDelayCost, RenewableResourceCapacityCost, get_constraints,
    )

    pjs.solve(schedule, constraints=get_constraints())          # the defaults
    pjs.solve(schedule, constraints=[                            # picked
        RenewableResourceCapacityCost(), ProjectDelayCost(), MakespanCost(weight=10),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`pjs.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a ``weight`` is in units
of the level in effect. Every constraint has one total. With an offset, ``clip=False`` is refused on hard;
medium takes it.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The makespan,
plus the square of the days beyond day 40::

    pjs.solve(schedule, constraints=[
        *get_constraints(),
        MakespanCost(exponent=2, offset=40),
    ])

``pjs.constraint_costs(schedule, picks)`` keys the second pick ``"makespan_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``non_renewable_resource_capacity_cost`` is ``NonRenewableResourceCapacityCost()``), one per file of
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

        get_constraints([RenewableResourceCapacityCost(), MakespanCost(weight=10)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `pjs.constraint_costs(schedule)` returns. Fetch it once and rescore it with other
    weights::

        raw = pjs.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [RenewableResourceCapacityCost(), MakespanCost(weight=10)])
        score(raw, [MakespanCost(), MakespanCost(exponent=2, offset=40)])

    The result equals the engine's: each total contributes ``weight * shape(cost, exponent, offset, clip)``,
    rounded when it is hard. Only the listed constraints are scored (None = the defaults). Unknown names raise
    ValueError. It is the engine-level (hard, soft): medium is folded into soft at 10^9 per unit.
    """
    return score_costs(costs, get_constraints(constraints))
