"""Every constraint of `optimaru.tournament_scheduling`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.assignment_count_imbalance_cost import AssignmentCountImbalanceCost
from ._constraints.confrontation_count_imbalance_cost import ConfrontationCountImbalanceCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.team_conflict_cost import TeamConflictCost
from ._constraints.team_unavailability_cost import TeamUnavailabilityCost

__all__ = [
    "AssignmentCountImbalanceCost",
    "ConfrontationCountImbalanceCost",
    "DisruptionCost",
    "TeamConflictCost",
    "TeamUnavailabilityCost",
    "assignment_count_imbalance_cost",
    "confrontation_count_imbalance_cost",
    "disruption_cost",
    "team_conflict_cost",
    "team_unavailability_cost",
]

assignment_count_imbalance_cost = AssignmentCountImbalanceCost()
confrontation_count_imbalance_cost = ConfrontationCountImbalanceCost()
disruption_cost = DisruptionCost()
team_conflict_cost = TeamConflictCost()
team_unavailability_cost = TeamUnavailabilityCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
