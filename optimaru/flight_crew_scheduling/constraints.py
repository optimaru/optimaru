"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `fcs.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.flight_crew_scheduling as fcs
    from optimaru.flight_crew_scheduling.constraints import (
        FlightConflictCost, RequiredSkillCost, get_constraints,
    )

    picks = [
        RequiredSkillCost(weight=500) if spec.name == "required_skill_cost" else spec
        for spec in get_constraints()
    ]
    solved = fcs.solve(schedule, constraints=picks)                     # one default changed
    solved = fcs.solve(schedule, constraints=[FlightConflictCost(), RequiredSkillCost()])   # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`fcs.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is an employee,
one without flights included.

The same constraint may be picked several times, each with its own knobs, and the picks add up. A conflict costs
10, and the conflicts an employee has beyond the first cost 10 times their square on top::

    fcs.solve(schedule, constraints=[
        *get_constraints(),
        FlightConflictCost(weight=10, exponent=2, offset=1),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``required_skill_cost`` is ``RequiredSkillCost()``), one per file of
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

        get_constraints([FlightConflictCost(), RequiredSkillCost(weight=500)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `fcs.constraint_costs(schedule)` returns. Fetch it once and rescore it with other
    weights::

        raw = fcs.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [FlightConflictCost(), RequiredSkillCost(weight=500)])
        score(raw, [FlightConflictCost(), FlightConflictCost(exponent=2, offset=1)])

    The result equals the engine's: each employee contributes ``weight * shape(cost, exponent, offset, clip)``,
    hard contributions rounded per employee. Only the listed constraints are scored (None = the defaults).
    Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
