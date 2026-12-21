"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`alb.solve(problem)`) scores every default constraint at its
default weight. This module is the alternative path next to it: pick
constraints, change weights, change levels, shape the cost, and pass the list to
`solve(problem, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.assembly_line_balancing as alb
    from optimaru.assembly_line_balancing.constraints import (
        StationCapacityCost, UsedStationsCost, WorkloadImbalanceCost, get_constraints,
    )

    solved = alb.solve(problem, constraints=get_constraints())  # the defaults as-is
    picks = [
        WorkloadImbalanceCost(weight=1) if spec.name == "workload_imbalance_cost" else spec
        for spec in get_constraints()
    ]
    solved = alb.solve(problem, constraints=picks)                     # one default changed
    solved = alb.solve(problem, constraints=[StationCapacityCost(), UsedStationsCost()])   # picked

Only listed constraints are scored — leave one out and its term disappears from
the score. (The module also carries ready-made default instances:
``station_capacity_cost`` is ``StationCapacityCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (1 for every constraint except the opt-in
               WorkloadImbalanceCost, 0). The problem carries no weights;
               ``alb.constraint_info()`` reports the defaults.
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| ** exponent``,
               per station for the per-station constraints and on the single
               total for the global ones (TaskPrecedenceCost,
               SameStationGroupsCost, UsedStationsCost, WorkloadImbalanceCost).
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so a station below the offset — an empty
               one (cost 0) included — lowers the penalty, and a global total
               below it does too. MaxStationsCost and ForbiddenTaskStationsCost
               evaluate only their own stations (from ``max_stations`` on, and the
               stations some task forbids; ``constraint_costs()`` lists them as
               ``"units"``), so ``clip=False`` charges those and no other. With
               an offset it is refused on hard (every constraint but UsedStationsCost and
               WorkloadImbalanceCost by default), because hard 0 must mean no
               violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs (its level included) and the picks add up. Every used station costs 1, and each one beyond
the fourth 10 on top::

    solved = alb.solve(problem, constraints=[
        *get_constraints(),
        UsedStationsCost(weight=10, offset=4),
    ])

``alb.constraint_costs(problem, picks)`` keys the second pick ``"used_stations_cost#2"``.

Names (`name`) are the C++ component names in snake_case
(``StationCapacityCost`` -> ``station_capacity_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`alb.list_constraints()`.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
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
    """Return the cost function. Without arguments, every default constraint.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        picks = [
            WorkloadImbalanceCost(weight=1) if spec.name == "workload_imbalance_cost" else spec
            for spec in get_constraints()
        ]
        get_constraints(picks)

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `alb.constraint_costs(problem)` returns: per constraint, the
    **raw** cost of each station (one total for the global constraints), before
    weight, exponent, offset and level rounding. Fetch it once and rescore with
    different weights without re-solving::

        raw = alb.constraint_costs(problem)
        score(raw)                                              # default set
        score(raw, [StationCapacityCost(), WorkloadImbalanceCost(weight=1)])
        score(raw, [UsedStationsCost(), UsedStationsCost(weight=10, offset=4)])

    No solver and no search are involved. The arithmetic matches the engine —
    each evaluated unit contributes ``weight * shape(cost, exponent, offset, clip)``
    and hard contributions are **rounded per unit** before summing (the same
    order as the engine; rounding the total afterwards gives different values
    for fractional hard weights). A second pick of a constraint reads the same
    raw costs with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
