"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `fab.solve(problem)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.semiconductor_scheduling as fab
    from optimaru.semiconductor_scheduling.constraints import (
        MachineEligibilityCost, MakespanCost, WeightedTardinessCost, get_constraints,
    )

    problem = fab.solve(problem, constraints=get_constraints())                       # the defaults
    problem = fab.solve(problem, constraints=[MachineEligibilityCost(), MakespanCost(),
                                              WeightedTardinessCost(weight=50)])      # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`fab.constraint_info()` reports the defaults. The levels are hard and soft (no medium). Every constraint has one
total, which the knobs shape. With an offset, ``clip=False`` is refused on hard.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The makespan
plus a steep penalty on every minute beyond 480::

    problem = fab.solve(problem, constraints=[
        *(spec for spec in get_constraints() if spec.name != "makespan_cost"),
        MakespanCost(),
        MakespanCost(weight=100, offset=480),
    ])

``fab.constraint_costs(problem, picks)`` keys the second pick ``"makespan_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``machine_eligibility_cost`` is ``MachineEligibilityCost()``), one per file of
# _constraints/. scripts/catalog.py writes the list.
from . import _catalog
from ._catalog import *  # noqa: F403

adopt_spec_classes(globals())

__all__ = ["Constraint", "Level", "Score", "get_constraints", "score"]
__all__ += _catalog.__all__


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    A constraint named several times is scored once per pick. An empty list raises ValueError.
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `fab.constraint_costs(problem)` returns. Fetch it once and rescore it with other weights::

        raw = fab.constraint_costs(problem)
        score(raw)                                              # default set
        score(raw, [MachineEligibilityCost(), WeightedTardinessCost(weight=50)])
        score(raw, [MakespanCost(), MakespanCost(weight=100, offset=480)])

    The result equals the engine's: each constraint contributes ``weight * shape(total, exponent, offset,
    clip)``, rounded when it is hard. Only the listed constraints are scored (None = the defaults). Unknown
    names and ``level="medium"`` raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
