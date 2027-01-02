"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `ts.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.tournament_scheduling as ts
    from optimaru.tournament_scheduling.constraints import (
        ConfrontationCountImbalanceCost, TeamConflictCost, TeamUnavailabilityCost,
        get_constraints,
    )

    ts.solve(schedule, constraints=get_constraints())           # the defaults
    ts.solve(schedule, constraints=[                             # picked
        TeamConflictCost(), TeamUnavailabilityCost(), ConfrontationCountImbalanceCost(weight=10),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`ts.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a weight is in units of
the level in effect; medium is folded into soft at 1e6 per unit (``MEDIUM_SCALE``). A unit is a team; the two
imbalance constraints have one total. TeamUnavailabilityCost evaluates only the teams with an unavailability
fact.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The meeting
imbalance, plus its square beyond 2::

    ts.solve(schedule, constraints=[
        *get_constraints(),
        ConfrontationCountImbalanceCost(exponent=2, offset=2),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``team_conflict_cost`` is ``TeamConflictCost()``), one per file of
# _constraints/. scripts/catalog.py writes the list.
from . import _catalog
from ._catalog import *  # noqa: F403

adopt_spec_classes(globals())

__all__ = ["Constraint", "Level", "Score", "get_constraints", "score"]
__all__ += _catalog.__all__


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([TeamConflictCost(), ConfrontationCountImbalanceCost(weight=10)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `ts.constraint_costs(schedule)` returns. Fetch it once and rescore it with other weights::

        raw = ts.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [TeamConflictCost(), ConfrontationCountImbalanceCost(weight=10)])
        score(raw, [TeamConflictCost(), TeamConflictCost(exponent=2, offset=1)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError. It is the engine-level (hard, soft), as in `schedule.score`: medium is folded into soft at
    1e6 per unit.
    """
    return score_costs(costs, get_constraints(constraints))
