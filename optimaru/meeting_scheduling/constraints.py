"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `ms.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.meeting_scheduling as ms
    from optimaru.meeting_scheduling.constraints import (
        MeetingOverlapCost, RoomConflictCost, get_constraints,
    )

    ms.solve(schedule, constraints=get_constraints())           # the defaults
    ms.solve(schedule, constraints=[                             # picked
        RoomConflictCost(), MeetingOverlapCost(weight=100),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`ms.constraint_info()` reports the defaults. A constraint may take any of the three levels, and its weight is in
units of that level. One medium unit is ``MEDIUM_SCALE`` (1e6) on the engine's soft level. The unit is a (time
grain, room) cell for the five per-meeting constraints; the seven that compare meetings have one total.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The overlap plus
its square beyond eight grains::

    ms.solve(schedule, constraints=[
        *get_constraints(),
        MeetingOverlapCost(weight=1, exponent=2, offset=8),
    ])

``ms.constraint_costs(schedule, picks)`` keys the second pick ``"meeting_overlap_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``overtime_cost`` is ``OvertimeCost()``), one per file of
# _constraints/. scripts/catalog.py writes the list.
from . import _catalog
from ._catalog import *  # noqa: F403

adopt_spec_classes(globals())

__all__ = ["Constraint", "Level", "Score", "get_constraints", "score"]
__all__ += _catalog.__all__


#: In no default set: it needs a reference plan, ``DisruptionCost(reference=...)``.


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function as a list of specs: None = the default set; a list replaces it::

        get_constraints([RoomConflictCost(), MeetingOverlapCost(weight=100)])

    An empty list raises ValueError. A constraint listed several times is scored once per pick.
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `ms.constraint_costs(schedule)` returns. Fetch it once and rescore it with other weights::

        raw = ms.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [RoomConflictCost(), MeetingOverlapCost(weight=100)])
        score(raw, [MeetingOverlapCost(), MeetingOverlapCost(exponent=2, offset=8)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError. It is the engine-level (hard, soft): medium is folded into soft at 1e6 per unit.
    """
    return score_costs(costs, get_constraints(constraints))
