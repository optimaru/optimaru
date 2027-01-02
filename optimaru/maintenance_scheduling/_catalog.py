"""Every constraint of `optimaru.maintenance_scheduling`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.after_ideal_end_date_cost import AfterIdealEndDateCost
from ._constraints.before_ideal_end_date_cost import BeforeIdealEndDateCost
from ._constraints.crew_conflict_cost import CrewConflictCost
from ._constraints.crew_workload_balance_cost import CrewWorkloadBalanceCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.max_end_date_cost import MaxEndDateCost
from ._constraints.max_parallel_jobs_cost import MaxParallelJobsCost
from ._constraints.min_start_date_cost import MinStartDateCost
from ._constraints.preferred_crew_cost import PreferredCrewCost
from ._constraints.tag_conflict_cost import TagConflictCost

__all__ = [
    "AfterIdealEndDateCost",
    "BeforeIdealEndDateCost",
    "CrewConflictCost",
    "CrewWorkloadBalanceCost",
    "DisruptionCost",
    "MaxEndDateCost",
    "MaxParallelJobsCost",
    "MinStartDateCost",
    "PreferredCrewCost",
    "TagConflictCost",
    "after_ideal_end_date_cost",
    "before_ideal_end_date_cost",
    "crew_conflict_cost",
    "crew_workload_balance_cost",
    "disruption_cost",
    "max_end_date_cost",
    "max_parallel_jobs_cost",
    "min_start_date_cost",
    "preferred_crew_cost",
    "tag_conflict_cost",
]

after_ideal_end_date_cost = AfterIdealEndDateCost()
before_ideal_end_date_cost = BeforeIdealEndDateCost()
crew_conflict_cost = CrewConflictCost()
crew_workload_balance_cost = CrewWorkloadBalanceCost()
disruption_cost = DisruptionCost()
max_end_date_cost = MaxEndDateCost()
max_parallel_jobs_cost = MaxParallelJobsCost()
min_start_date_cost = MinStartDateCost()
preferred_crew_cost = PreferredCrewCost()
tag_conflict_cost = TagConflictCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
