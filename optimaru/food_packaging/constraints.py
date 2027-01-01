"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `fp.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.food_packaging as fp
    from optimaru.food_packaging.constraints import (
        MaxEndTimeCost, SquaredMakespanCost, UnassignedJobsCost, get_constraints,
    )

    fp.solve(schedule, constraints=get_constraints())           # the defaults
    fp.solve(schedule, constraints=[                             # picked
        MaxEndTimeCost(), UnassignedJobsCost(), SquaredMakespanCost(weight=10),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`fp.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a ``weight`` is in units
of the level in effect. A unit is a line, an empty one included; the unassigned pool is none.
OperatorCleaningConflictCost and UnassignedJobsCost have one total. With an offset, ``clip=False`` is refused on
hard; medium takes it.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Lateness past
the deadline per line, plus its square beyond 30 minutes::

    fp.solve(schedule, constraints=[
        MaxEndTimeCost(),
        MaxEndTimeCost(exponent=2, offset=30),
        *[spec for spec in get_constraints() if spec.name != "max_end_time_cost"],
    ])

``fp.constraint_costs(schedule, picks)`` keys the second pick ``"max_end_time_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import ListDisruption as ListDisruption
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.max_end_time_cost import MaxEndTimeCost
from ._constraints.after_ideal_end_time_cost import AfterIdealEndTimeCost
from ._constraints.squared_makespan_cost import SquaredMakespanCost
from ._constraints.operator_cleaning_conflict_cost import OperatorCleaningConflictCost
from ._constraints.unassigned_jobs_cost import UnassignedJobsCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AfterIdealEndTimeCost",
    "Constraint",
    "DisruptionCost",
    "Level",
    "MaxEndTimeCost",
    "OperatorCleaningConflictCost",
    "Score",
    "SquaredMakespanCost",
    "UnassignedJobsCost",
    "after_ideal_end_time_cost",
    "disruption_cost",
    "get_constraints",
    "max_end_time_cost",
    "operator_cleaning_conflict_cost",
    "score",
    "squared_makespan_cost",
    "unassigned_jobs_cost",
]


#: Ready-made default instances (``max_end_time_cost`` is ``MaxEndTimeCost()``).
max_end_time_cost = MaxEndTimeCost()
after_ideal_end_time_cost = AfterIdealEndTimeCost()
squared_makespan_cost = SquaredMakespanCost()
operator_cleaning_conflict_cost = OperatorCleaningConflictCost()
unassigned_jobs_cost = UnassignedJobsCost()

#: The default set, in the order of `fp.list_constraints()`. disruption_cost is not in it: it needs a reference
#: plan.
disruption_cost = DisruptionCost()

_DEFAULTS = (
    max_end_time_cost,
    after_ideal_end_time_cost,
    squared_makespan_cost,
    operator_cleaning_conflict_cost,
    unassigned_jobs_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    A constraint named several times is scored once per pick. An empty list raises ValueError::

        get_constraints([MaxEndTimeCost(), SquaredMakespanCost(weight=10)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `fp.constraint_costs(schedule)` returns. Fetch it once and rescore it with other weights::

        raw = fp.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [MaxEndTimeCost(), SquaredMakespanCost(weight=10)])
        score(raw, [MaxEndTimeCost(), MaxEndTimeCost(exponent=2, offset=30)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError. It is the engine-level (hard, soft): medium is folded into soft at 10^10 per unit.
    """
    return score_costs(costs, get_constraints(constraints))
