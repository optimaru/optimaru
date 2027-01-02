"""Every constraint of `optimaru.sports_league_scheduling`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.away_to_away_hop_cost import AwayToAwayHopCost
from ._constraints.away_to_end_hop_cost import AwayToEndHopCost
from ._constraints.away_to_home_hop_cost import AwayToHomeHopCost
from ._constraints.consecutive_away_matches_cost import ConsecutiveAwayMatchesCost
from ._constraints.consecutive_home_matches_cost import ConsecutiveHomeMatchesCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.home_to_away_hop_cost import HomeToAwayHopCost
from ._constraints.repeat_match_on_next_day_cost import RepeatMatchOnNextDayCost
from ._constraints.start_to_away_hop_cost import StartToAwayHopCost
from ._constraints.team_conflict_cost import TeamConflictCost
from ._constraints.workday_classic_matches_cost import WorkdayClassicMatchesCost

__all__ = [
    "AwayToAwayHopCost",
    "AwayToEndHopCost",
    "AwayToHomeHopCost",
    "ConsecutiveAwayMatchesCost",
    "ConsecutiveHomeMatchesCost",
    "DisruptionCost",
    "HomeToAwayHopCost",
    "RepeatMatchOnNextDayCost",
    "StartToAwayHopCost",
    "TeamConflictCost",
    "WorkdayClassicMatchesCost",
    "away_to_away_hop_cost",
    "away_to_end_hop_cost",
    "away_to_home_hop_cost",
    "consecutive_away_matches_cost",
    "consecutive_home_matches_cost",
    "disruption_cost",
    "home_to_away_hop_cost",
    "repeat_match_on_next_day_cost",
    "start_to_away_hop_cost",
    "team_conflict_cost",
    "workday_classic_matches_cost",
]

away_to_away_hop_cost = AwayToAwayHopCost()
away_to_end_hop_cost = AwayToEndHopCost()
away_to_home_hop_cost = AwayToHomeHopCost()
consecutive_away_matches_cost = ConsecutiveAwayMatchesCost()
consecutive_home_matches_cost = ConsecutiveHomeMatchesCost()
disruption_cost = DisruptionCost()
home_to_away_hop_cost = HomeToAwayHopCost()
repeat_match_on_next_day_cost = RepeatMatchOnNextDayCost()
start_to_away_hop_cost = StartToAwayHopCost()
team_conflict_cost = TeamConflictCost()
workday_classic_matches_cost = WorkdayClassicMatchesCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
