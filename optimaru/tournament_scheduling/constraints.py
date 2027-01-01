"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `ts.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.tournament_scheduling as ts
    from optimaru.tournament_scheduling.constraints import (
        ConfrontationCountImbalanceCost, TeamConflictCost, TeamUnavailabilityCost,
        get_constraints,
    )

    ts.solve(schedule, constraints=get_constraints())           # the defaults
    ts.solve(schedule, constraints=[                             # picked
        TeamConflictCost(), TeamUnavailabilityCost(), ConfrontationCountImbalanceCost(weight=10),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`ts.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a weight is in units of
the level in effect; medium is folded into soft at 1e6 per unit (``MEDIUM_SCALE``). A unit is a team; the two
imbalance constraints have one total. TeamUnavailabilityCost evaluates only the teams with an unavailability
fact.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The meeting
imbalance, plus its square beyond 2::

    ts.solve(schedule, constraints=[
        *get_constraints(),
        ConfrontationCountImbalanceCost(exponent=2, offset=2),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.team_conflict_cost import TeamConflictCost
from ._constraints.team_unavailability_cost import TeamUnavailabilityCost
from ._constraints.assignment_count_imbalance_cost import AssignmentCountImbalanceCost
from ._constraints.confrontation_count_imbalance_cost import ConfrontationCountImbalanceCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AssignmentCountImbalanceCost",
    "ConfrontationCountImbalanceCost",
    "Constraint",
    "DisruptionCost",
    "Level",
    "Score",
    "TeamConflictCost",
    "TeamUnavailabilityCost",
    "assignment_count_imbalance_cost",
    "confrontation_count_imbalance_cost",
    "disruption_cost",
    "get_constraints",
    "score",
    "team_conflict_cost",
    "team_unavailability_cost",
]


#: Ready-made default instances (``team_conflict_cost`` is ``TeamConflictCost()``).
team_conflict_cost = TeamConflictCost()
team_unavailability_cost = TeamUnavailabilityCost()
assignment_count_imbalance_cost = AssignmentCountImbalanceCost()
confrontation_count_imbalance_cost = ConfrontationCountImbalanceCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    team_conflict_cost,
    team_unavailability_cost,
    assignment_count_imbalance_cost,
    confrontation_count_imbalance_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([TeamConflictCost(), ConfrontationCountImbalanceCost(weight=10)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `ts.constraint_costs(schedule)` returns. Fetch it once and rescore it with other weights::

        raw = ts.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [TeamConflictCost(), ConfrontationCountImbalanceCost(weight=10)])
        score(raw, [TeamConflictCost(), TeamConflictCost(exponent=2, offset=1)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    contributions rounded per unit. Only the listed constraints are scored (None = the defaults). Unknown names
    raise ValueError. It is the engine-level (hard, soft), as in `schedule.score`: medium is folded into soft at
    1e6 per unit.
    """
    return score_costs(costs, get_constraints(constraints))
