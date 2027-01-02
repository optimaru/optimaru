"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `cs.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.conference_scheduling as cs
    from optimaru.conference_scheduling.constraints import (
        ContentConflictCost, RoomConflictCost, get_constraints,
    )

    cs.solve(schedule, constraints=get_constraints())           # the defaults
    cs.solve(schedule, constraints=[                             # picked
        RoomConflictCost(), ContentConflictCost(weight=500),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`cs.constraint_info()` reports the defaults. The levels are hard and soft (no medium), and every constraint has
one total. `AudienceTypeDiversityCost`, `AudienceLevelDiversityCost` and `LanguageDiversityCost` are rewards:
their raw cost is <= 0, a higher weight raises the score, and ``level="hard"`` raises ValueError.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The
content-conflict minutes plus their square beyond one hour::

    cs.solve(schedule, constraints=[
        RoomConflictCost(),
        ContentConflictCost(),
        ContentConflictCost(weight=1, exponent=2, offset=60),
    ])

``cs.constraint_costs(schedule, picks)`` keys the second pick ``"content_conflict_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``talk_type_incompatibility_cost`` is ``TalkTypeIncompatibilityCost()``), one per file of
# _constraints/. scripts/catalog.py writes the list.
from . import _catalog
from ._catalog import *  # noqa: F403

adopt_spec_classes(globals())

__all__ = ["Constraint", "Level", "Score", "get_constraints", "score"]
__all__ += _catalog.__all__


#: In no default set: it needs a reference plan, ``DisruptionCost(reference=...)``.


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function as a list of specs: None = the default set; a list replaces it::

        get_constraints([RoomConflictCost(), ContentConflictCost(weight=500)])

    An empty list raises ValueError. A constraint listed several times is scored once per pick.
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `cs.constraint_costs(schedule)` returns. Fetch it once and rescore it with other weights::

        raw = cs.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [RoomConflictCost(), ContentConflictCost(weight=500)])
        score(raw, [ContentConflictCost(), ContentConflictCost(exponent=2, offset=60)])

    The result equals the engine's: each total contributes ``weight * shape(cost, exponent, offset, clip)``,
    hard contributions rounded per constraint. Only the listed constraints are scored (None = the defaults).
    Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
