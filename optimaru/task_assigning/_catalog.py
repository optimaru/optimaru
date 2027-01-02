"""Every constraint of `optimaru.task_assigning`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.critical_priority_task_end_time_cost import CriticalPriorityTaskEndTimeCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.employee_workload_balance_cost import EmployeeWorkloadBalanceCost
from ._constraints.forbidden_employee_cost import ForbiddenEmployeeCost
from ._constraints.major_priority_task_end_time_cost import MajorPriorityTaskEndTimeCost
from ._constraints.max_tasks_per_employee_cost import MaxTasksPerEmployeeCost
from ._constraints.minor_priority_task_end_time_cost import MinorPriorityTaskEndTimeCost
from ._constraints.preferred_employee_cost import PreferredEmployeeCost
from ._constraints.required_skill_cost import RequiredSkillCost
from ._constraints.squared_makespan_cost import SquaredMakespanCost
from ._constraints.task_deadline_cost import TaskDeadlineCost
from ._constraints.task_group_split_cost import TaskGroupSplitCost
from ._constraints.task_precedence_cost import TaskPrecedenceCost
from ._constraints.unassigned_tasks_cost import UnassignedTasksCost

__all__ = [
    "CriticalPriorityTaskEndTimeCost",
    "DisruptionCost",
    "EmployeeWorkloadBalanceCost",
    "ForbiddenEmployeeCost",
    "MajorPriorityTaskEndTimeCost",
    "MaxTasksPerEmployeeCost",
    "MinorPriorityTaskEndTimeCost",
    "PreferredEmployeeCost",
    "RequiredSkillCost",
    "SquaredMakespanCost",
    "TaskDeadlineCost",
    "TaskGroupSplitCost",
    "TaskPrecedenceCost",
    "UnassignedTasksCost",
    "critical_priority_task_end_time_cost",
    "disruption_cost",
    "employee_workload_balance_cost",
    "forbidden_employee_cost",
    "major_priority_task_end_time_cost",
    "max_tasks_per_employee_cost",
    "minor_priority_task_end_time_cost",
    "preferred_employee_cost",
    "required_skill_cost",
    "squared_makespan_cost",
    "task_deadline_cost",
    "task_group_split_cost",
    "task_precedence_cost",
    "unassigned_tasks_cost",
]

critical_priority_task_end_time_cost = CriticalPriorityTaskEndTimeCost()
disruption_cost = DisruptionCost()
employee_workload_balance_cost = EmployeeWorkloadBalanceCost()
forbidden_employee_cost = ForbiddenEmployeeCost()
major_priority_task_end_time_cost = MajorPriorityTaskEndTimeCost()
max_tasks_per_employee_cost = MaxTasksPerEmployeeCost()
minor_priority_task_end_time_cost = MinorPriorityTaskEndTimeCost()
preferred_employee_cost = PreferredEmployeeCost()
required_skill_cost = RequiredSkillCost()
squared_makespan_cost = SquaredMakespanCost()
task_deadline_cost = TaskDeadlineCost()
task_group_split_cost = TaskGroupSplitCost()
task_precedence_cost = TaskPrecedenceCost()
unassigned_tasks_cost = UnassignedTasksCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
