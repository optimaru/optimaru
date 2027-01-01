"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `mnt.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.maintenance_scheduling as mnt
    from optimaru.maintenance_scheduling.constraints import (
        CrewConflictCost, TagConflictCost, get_constraints,
    )

    mnt.solve(schedule, constraints=get_constraints())          # the defaults
    mnt.solve(schedule, constraints=[                           # picked
        CrewConflictCost(), TagConflictCost(weight=10_000),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`mnt.constraint_info()` reports the defaults. The levels are hard and soft (no medium). The four date
constraints have one cost per (start date, crew) cell, the two conflict constraints one total. With an offset,
``clip=False`` is refused on hard; on soft it also shapes the empty cells.

The same constraint may be picked several times, each with its own knobs, and the picks add up. A tag conflict
at 1000 per day, plus 100 times the square of the days beyond ten::

    mnt.solve(schedule, constraints=[
        *get_constraints(),
        TagConflictCost(weight=100, exponent=2, offset=10),
    ])

``mnt.constraint_costs(schedule, picks)`` keys the second pick ``"tag_conflict_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.min_start_date_cost import MinStartDateCost
from ._constraints.max_end_date_cost import MaxEndDateCost
from ._constraints.before_ideal_end_date_cost import BeforeIdealEndDateCost
from ._constraints.after_ideal_end_date_cost import AfterIdealEndDateCost
from ._constraints.crew_conflict_cost import CrewConflictCost
from ._constraints.tag_conflict_cost import TagConflictCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.crew_workload_balance_cost import CrewWorkloadBalanceCost
from ._constraints.max_parallel_jobs_cost import MaxParallelJobsCost
from ._constraints.preferred_crew_cost import PreferredCrewCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AfterIdealEndDateCost",
    "BeforeIdealEndDateCost",
    "Constraint",
    "CrewConflictCost",
    "CrewWorkloadBalanceCost",
    "DisruptionCost",
    "Level",
    "MaxEndDateCost",
    "MaxParallelJobsCost",
    "MinStartDateCost",
    "PreferredCrewCost",
    "Score",
    "TagConflictCost",
    "after_ideal_end_date_cost",
    "before_ideal_end_date_cost",
    "crew_conflict_cost",
    "crew_workload_balance_cost",
    "disruption_cost",
    "enterprise_constraints",
    "get_constraints",
    "max_end_date_cost",
    "max_parallel_jobs_cost",
    "min_start_date_cost",
    "preferred_crew_cost",
    "score",
    "tag_conflict_cost",
]


min_start_date_cost = MinStartDateCost()
max_end_date_cost = MaxEndDateCost()
before_ideal_end_date_cost = BeforeIdealEndDateCost()
after_ideal_end_date_cost = AfterIdealEndDateCost()
crew_conflict_cost = CrewConflictCost()
tag_conflict_cost = TagConflictCost()

#: In no default set: it needs a reference plan.
disruption_cost = DisruptionCost()

# The default set, in the order of `mnt.list_constraints()`.
_DEFAULTS = (
    min_start_date_cost,
    max_end_date_cost,
    before_ideal_end_date_cost,
    after_ideal_end_date_cost,
    crew_conflict_cost,
    tag_conflict_cost,
)


# The Enterprise edition's constraints, solved on the optimaru API. This engine checks their parameters and
# raises optimaru.EnterpriseOnlyError when asked to score one.


crew_workload_balance_cost = CrewWorkloadBalanceCost()
max_parallel_jobs_cost = MaxParallelJobsCost()
preferred_crew_cost = PreferredCrewCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case, one ready-made instance each.

    An Enterprise account solves them on the optimaru API; this engine raises `optimaru.EnterpriseOnlyError` for
    them.
    """
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    A constraint named several times is scored once per pick. An empty list raises ValueError::

        get_constraints([CrewConflictCost(), TagConflictCost(weight=10_000)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `mnt.constraint_costs(schedule)` returns. Fetch it once and rescore it with other
    weights::

        raw = mnt.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [CrewConflictCost(), TagConflictCost(weight=10_000)])
        score(raw, [TagConflictCost(), TagConflictCost(exponent=2, offset=10)])

    The result equals the engine's: each (start date, crew) cell or total contributes ``weight * shape(cost,
    exponent, offset, clip)``, hard contributions rounded per unit. Only the listed constraints are scored (None
    = the defaults). Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
