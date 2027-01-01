"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `sl.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.sports_league_scheduling as sl
    from optimaru.sports_league_scheduling.constraints import (
        TeamConflictCost, WorkdayClassicMatchesCost, get_constraints,
    )

    sl.solve(schedule, constraints=get_constraints())          # the defaults
    sl.solve(schedule, constraints=[                           # picked
        TeamConflictCost(), WorkdayClassicMatchesCost(weight=10_000),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`sl.constraint_info()` reports the defaults. The levels are hard and soft (no medium). StartToAwayHopCost,
AwayToEndHopCost and WorkdayClassicMatchesCost have one cost per round, the others one total. The five travel
costs (`*_hop_cost`) are in km. With an offset, ``clip=False`` is refused on hard; on soft it also shapes the
empty rounds.

The same constraint may be picked several times, each with its own knobs, and the picks add up. Away-to-away
travel at 1 per km, plus 0.01 times the square of the km beyond 1000::

    sl.solve(schedule, constraints=[
        *get_constraints(),
        AwayToAwayHopCost(weight=0.01, exponent=2, offset=1000),
    ])

``sl.constraint_costs(schedule, picks)`` keys the second pick ``"away_to_away_hop_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.team_conflict_cost import TeamConflictCost
from ._constraints.consecutive_home_matches_cost import ConsecutiveHomeMatchesCost
from ._constraints.consecutive_away_matches_cost import ConsecutiveAwayMatchesCost
from ._constraints.repeat_match_on_next_day_cost import RepeatMatchOnNextDayCost
from ._constraints.start_to_away_hop_cost import StartToAwayHopCost
from ._constraints.home_to_away_hop_cost import HomeToAwayHopCost
from ._constraints.away_to_away_hop_cost import AwayToAwayHopCost
from ._constraints.away_to_home_hop_cost import AwayToHomeHopCost
from ._constraints.away_to_end_hop_cost import AwayToEndHopCost
from ._constraints.workday_classic_matches_cost import WorkdayClassicMatchesCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AwayToAwayHopCost",
    "AwayToEndHopCost",
    "AwayToHomeHopCost",
    "ConsecutiveAwayMatchesCost",
    "ConsecutiveHomeMatchesCost",
    "Constraint",
    "DisruptionCost",
    "HomeToAwayHopCost",
    "Level",
    "RepeatMatchOnNextDayCost",
    "Score",
    "StartToAwayHopCost",
    "TeamConflictCost",
    "WorkdayClassicMatchesCost",
    "away_to_away_hop_cost",
    "away_to_end_hop_cost",
    "away_to_home_hop_cost",
    "consecutive_away_matches_cost",
    "consecutive_home_matches_cost",
    "disruption_cost",
    "get_constraints",
    "home_to_away_hop_cost",
    "repeat_match_on_next_day_cost",
    "score",
    "start_to_away_hop_cost",
    "team_conflict_cost",
    "workday_classic_matches_cost",
]


start_to_away_hop_cost = StartToAwayHopCost()
away_to_end_hop_cost = AwayToEndHopCost()
workday_classic_matches_cost = WorkdayClassicMatchesCost()
team_conflict_cost = TeamConflictCost()
consecutive_home_matches_cost = ConsecutiveHomeMatchesCost()
consecutive_away_matches_cost = ConsecutiveAwayMatchesCost()
repeat_match_on_next_day_cost = RepeatMatchOnNextDayCost()
home_to_away_hop_cost = HomeToAwayHopCost()
away_to_away_hop_cost = AwayToAwayHopCost()
away_to_home_hop_cost = AwayToHomeHopCost()

#: In no default set: it needs a reference plan.
disruption_cost = DisruptionCost()

# The default set, in the order of `sl.list_constraints()`.
_DEFAULTS = (
    start_to_away_hop_cost,
    away_to_end_hop_cost,
    workday_classic_matches_cost,
    team_conflict_cost,
    consecutive_home_matches_cost,
    consecutive_away_matches_cost,
    repeat_match_on_next_day_cost,
    home_to_away_hop_cost,
    away_to_away_hop_cost,
    away_to_home_hop_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    A constraint named several times is scored once per pick. An empty list raises ValueError::

        get_constraints([TeamConflictCost(), WorkdayClassicMatchesCost(weight=10_000)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `sl.constraint_costs(schedule)` returns. Fetch it once and rescore it with other weights::

        raw = sl.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [TeamConflictCost(), WorkdayClassicMatchesCost(weight=10_000)])
        score(raw, [AwayToAwayHopCost(), AwayToAwayHopCost(exponent=2, offset=1000)])

    The result equals the engine's: each round or total contributes ``weight * shape(cost, exponent, offset,
    clip)``, hard contributions rounded per unit. Only the listed constraints are scored (None = the defaults).
    Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
