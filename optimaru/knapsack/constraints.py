"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `knapsack.solve(problem)` scores every default constraint at its default weight. With
a list, only the listed constraints are scored::

    from optimaru import knapsack
    from optimaru.knapsack.constraints import (
        KnapsackCapacityCost, MandatoryItemsCost, SelectedValueCost, get_constraints,
    )

    picks = [
        SelectedValueCost(weight=2) if spec.name == "selected_value_cost" else spec
        for spec in get_constraints()
    ]
    solved = knapsack.solve(problem, constraints=picks)                     # one default changed
    solved = knapsack.solve(problem, constraints=[  # picked
        KnapsackCapacityCost(), MandatoryItemsCost(), SelectedValueCost(),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`knapsack.constraint_info()` reports the defaults. The levels are hard and soft (no medium). Every constraint
has one total, which the knobs shape. SelectedValueCost is a reward (raw cost ``-value``): ``level="hard"``
raises ValueError, a threshold offset rewards only the value beyond it, and with ``clip=False`` the offset is
added to the reward.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The resource
overflow plus its square beyond 10 units::

    solved = knapsack.solve(problem, constraints=[
        KnapsackCapacityCost(),
        ResourceCapacityCost(),
        ResourceCapacityCost(exponent=2, offset=10),
        SelectedValueCost(),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``knapsack_capacity_cost`` is ``KnapsackCapacityCost()``), one per file of
# _constraints/. scripts/catalog.py writes the list.
from . import _catalog
from ._catalog import *  # noqa: F403

adopt_spec_classes(globals())

__all__ = ["Constraint", "Level", "Score", "get_constraints", "score"]
__all__ += _catalog.__all__


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. To change one default::

        picks = [
            SelectedValueCost(weight=2) if spec.name == "selected_value_cost" else spec
            for spec in get_constraints()
        ]
        get_constraints(picks)
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `knapsack.constraint_costs(problem)` returns. Fetch it once and rescore it with other
    weights::

        raw = knapsack.constraint_costs(problem)
        score(raw)                                              # default set
        score(raw, [KnapsackCapacityCost(), SelectedValueCost(weight=2)])
        score(raw, [MandatoryItemsCost(), MandatoryItemsCost(exponent=2, offset=1)])

    The result equals the engine's: each constraint contributes ``weight * shape(cost, exponent, offset,
    clip)``, hard contributions rounded per constraint. Only the listed constraints are scored (None = the
    defaults). Unknown names, ``level="medium"`` and ``level="hard"`` on ``selected_value_cost`` raise
    ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
