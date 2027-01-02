"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `alb.solve(problem)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.assembly_line_balancing as alb
    from optimaru.assembly_line_balancing.constraints import (
        StationCapacityCost, UsedStationsCost, WorkloadImbalanceCost, get_constraints,
    )

    picks = [
        WorkloadImbalanceCost(weight=1) if spec.name == "workload_imbalance_cost" else spec
        for spec in get_constraints()
    ]
    solved = alb.solve(problem, constraints=picks)                     # one default changed
    solved = alb.solve(problem, constraints=[StationCapacityCost(), UsedStationsCost()])   # picked

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`alb.constraint_info()` reports the defaults. The levels are hard and soft (no medium). A unit is a station;
TaskPrecedenceCost, SameStationGroupsCost, UsedStationsCost and WorkloadImbalanceCost have one total.
MaxStationsCost and ForbiddenTaskStationsCost evaluate only the stations from ``max_stations`` on and those some
task forbids.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Every used
station costs 1, each one beyond the fourth 10 more::

    solved = alb.solve(problem, constraints=[
        *get_constraints(),
        UsedStationsCost(weight=10, offset=4),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# Every spec class and its ready-made instance (``station_capacity_cost`` is ``StationCapacityCost()``), one per file of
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
            WorkloadImbalanceCost(weight=1) if spec.name == "workload_imbalance_cost" else spec
            for spec in get_constraints()
        ]
        get_constraints(picks)
    """
    return select(constraints, _catalog.DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `alb.constraint_costs(problem)` returns. Fetch it once and rescore it with other weights::

        raw = alb.constraint_costs(problem)
        score(raw)                                              # default set
        score(raw, [StationCapacityCost(), WorkloadImbalanceCost(weight=1)])
        score(raw, [UsedStationsCost(), UsedStationsCost(weight=10, offset=4)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
