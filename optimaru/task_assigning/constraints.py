"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `ta.solve(solution)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.task_assigning as ta
    from optimaru.task_assigning.constraints import (
        RequiredSkillCost, SquaredMakespanCost, UnassignedTasksCost, get_constraints,
    )

    ta.solve(solution, constraints=get_constraints())           # the defaults
    ta.solve(solution, constraints=[                             # picked
        RequiredSkillCost(), UnassignedTasksCost(), SquaredMakespanCost(weight=10),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`ta.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a weight is in units of
the level in effect. A unit is an employee, idle ones included; UnassignedTasksCost has one total.

Medium is folded in below hard (``engine.hard = hard * 10^9 + medium``), so ``clip=False`` with an offset is
refused on both: hard 0 must mean no violation. The makespan and the priority end times share the soft level;
the default weight 10^7 of SquaredMakespanCost keeps it above them.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The critical end
times per employee, plus the square of the part beyond 120 minutes::

    ta.solve(solution, constraints=[
        *get_constraints(),
        CriticalPriorityTaskEndTimeCost(exponent=2, offset=120),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import ListDisruption as ListDisruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``required_skill_cost`` is ``RequiredSkillCost()``), one per file of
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

        get_constraints([RequiredSkillCost(), SquaredMakespanCost(weight=10)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `ta.constraint_costs(solution)` returns. Fetch it once and rescore it with other weights::

        raw = ta.constraint_costs(solution)
        score(raw)                     # default set
        score(raw, [RequiredSkillCost(), SquaredMakespanCost(weight=10)])
        score(raw, [MinorPriorityTaskEndTimeCost(), MinorPriorityTaskEndTimeCost(exponent=2, offset=60)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    and medium contributions rounded per unit. Only the listed constraints are scored (None = the defaults).
    Unknown names raise ValueError. It is the engine-level (hard, soft): ``hard * 10^9 + soft0`` and, at the
    default weights, ``soft1 * 10^7 + soft2``.
    """
    return score_costs(costs, get_constraints(constraints))
