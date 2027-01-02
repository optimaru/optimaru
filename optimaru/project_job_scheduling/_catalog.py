"""Every constraint of `optimaru.project_job_scheduling`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.job_time_window_cost import JobTimeWindowCost
from ._constraints.makespan_cost import MakespanCost
from ._constraints.non_renewable_resource_capacity_cost import NonRenewableResourceCapacityCost
from ._constraints.project_deadline_cost import ProjectDeadlineCost
from ._constraints.project_delay_cost import ProjectDelayCost
from ._constraints.renewable_resource_capacity_cost import RenewableResourceCapacityCost
from ._constraints.resource_leveling_cost import ResourceLevelingCost
from ._constraints.weighted_project_delay_cost import WeightedProjectDelayCost

__all__ = [
    "DisruptionCost",
    "JobTimeWindowCost",
    "MakespanCost",
    "NonRenewableResourceCapacityCost",
    "ProjectDeadlineCost",
    "ProjectDelayCost",
    "RenewableResourceCapacityCost",
    "ResourceLevelingCost",
    "WeightedProjectDelayCost",
    "disruption_cost",
    "job_time_window_cost",
    "makespan_cost",
    "non_renewable_resource_capacity_cost",
    "project_deadline_cost",
    "project_delay_cost",
    "renewable_resource_capacity_cost",
    "resource_leveling_cost",
    "weighted_project_delay_cost",
]

disruption_cost = DisruptionCost()
job_time_window_cost = JobTimeWindowCost()
makespan_cost = MakespanCost()
non_renewable_resource_capacity_cost = NonRenewableResourceCapacityCost()
project_deadline_cost = ProjectDeadlineCost()
project_delay_cost = ProjectDelayCost()
renewable_resource_capacity_cost = RenewableResourceCapacityCost()
resource_leveling_cost = ResourceLevelingCost()
weighted_project_delay_cost = WeightedProjectDelayCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
