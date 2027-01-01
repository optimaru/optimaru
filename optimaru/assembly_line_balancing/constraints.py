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

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.station_capacity_cost import StationCapacityCost
from ._constraints.task_precedence_cost import TaskPrecedenceCost
from ._constraints.max_stations_cost import MaxStationsCost
from ._constraints.task_station_bounds_cost import TaskStationBoundsCost
from ._constraints.fixed_task_stations_cost import FixedTaskStationsCost
from ._constraints.forbidden_task_stations_cost import ForbiddenTaskStationsCost
from ._constraints.same_station_groups_cost import SameStationGroupsCost
from ._constraints.different_station_pairs_cost import DifferentStationPairsCost
from ._constraints.used_stations_cost import UsedStationsCost
from ._constraints.workload_imbalance_cost import WorkloadImbalanceCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "Constraint",
    "DifferentStationPairsCost",
    "DisruptionCost",
    "FixedTaskStationsCost",
    "ForbiddenTaskStationsCost",
    "Level",
    "MaxStationsCost",
    "SameStationGroupsCost",
    "Score",
    "StationCapacityCost",
    "TaskPrecedenceCost",
    "TaskStationBoundsCost",
    "UsedStationsCost",
    "WorkloadImbalanceCost",
    "different_station_pairs_cost",
    "disruption_cost",
    "fixed_task_stations_cost",
    "forbidden_task_stations_cost",
    "get_constraints",
    "max_stations_cost",
    "same_station_groups_cost",
    "score",
    "station_capacity_cost",
    "task_precedence_cost",
    "task_station_bounds_cost",
    "used_stations_cost",
    "workload_imbalance_cost",
]


#: Ready-made default instances (``station_capacity_cost`` is ``StationCapacityCost()``).
station_capacity_cost = StationCapacityCost()
task_precedence_cost = TaskPrecedenceCost()
max_stations_cost = MaxStationsCost()
task_station_bounds_cost = TaskStationBoundsCost()
fixed_task_stations_cost = FixedTaskStationsCost()
forbidden_task_stations_cost = ForbiddenTaskStationsCost()
same_station_groups_cost = SameStationGroupsCost()
different_station_pairs_cost = DifferentStationPairsCost()
used_stations_cost = UsedStationsCost()
workload_imbalance_cost = WorkloadImbalanceCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    station_capacity_cost,
    task_precedence_cost,
    max_stations_cost,
    task_station_bounds_cost,
    fixed_task_stations_cost,
    forbidden_task_stations_cost,
    same_station_groups_cost,
    different_station_pairs_cost,
    used_stations_cost,
    workload_imbalance_cost,
)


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
    return select(constraints, _DEFAULTS)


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
