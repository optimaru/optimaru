"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `cl.solve(problem)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.container_loading as cl
    from optimaru.container_loading.constraints import (
        ContainerWeightCost, UnplacedItemCost, UsedContainerCost, UsedLengthCost, get_constraints,
    )

    picks = [
        UsedLengthCost(weight=0.001) if spec.name == "used_length_cost" else spec
        for spec in get_constraints()
    ]
    cl.solve(problem, constraints=picks)                       # one default changed
    cl.solve(problem, constraints=[                            # picked
        UnplacedItemCost(), ContainerWeightCost(), UsedContainerCost(),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`cl.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a container, an
empty one included; `GroupSplitCost`, `IncompleteGroupCost` and `SingleContainerCost` have one total.
`UsedLengthCost`, `LoadBalanceCost` and `ShippingCost` have weight 0: they score nothing until picked with a
weight.

The same constraint may be picked several times, each with its own knobs, and the picks add up.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import ListDisruption as ListDisruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``unplaced_item_cost`` is ``UnplacedItemCost()``), one per file of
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

        get_constraints([UnplacedItemCost(), UsedContainerCost(weight=10)])
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `cl.constraint_costs(problem)` returns. Fetch it once and rescore it with other weights::

        raw = cl.constraint_costs(problem)
        score(raw)                     # default set
        score(raw, [UnplacedItemCost(), UsedContainerCost(weight=10)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
