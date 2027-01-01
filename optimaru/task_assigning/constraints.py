"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `ta.solve(solution)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.task_assigning as ta
    from optimaru.task_assigning.constraints import (
        RequiredSkillCost, SquaredMakespanCost, UnassignedTasksCost, get_constraints,
    )

    ta.solve(solution, constraints=get_constraints())           # the defaults
    ta.solve(solution, constraints=[                             # picked
        RequiredSkillCost(), UnassignedTasksCost(), SquaredMakespanCost(weight=10),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`ta.constraint_info()` reports the defaults. The levels are hard, medium and soft, and a weight is in units of
the level in effect. A unit is an employee, idle ones included; UnassignedTasksCost has one total.

Medium is folded in below hard (``engine.hard = hard * 10^9 + medium``), so ``clip=False`` with an offset is
refused on both: hard 0 must mean no violation. The makespan and the priority end times share the soft level;
the default weight 10^7 of SquaredMakespanCost keeps it above them.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The critical end
times per employee, plus the square of the part beyond 120 minutes::

    ta.solve(solution, constraints=[
        *get_constraints(),
        CriticalPriorityTaskEndTimeCost(exponent=2, offset=120),
    ])
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import ListDisruption as ListDisruption
from .._enterprise_constraint import EnterpriseConstraint as EnterpriseConstraint
from .._enterprise_constraint import enterprise_constraints as _enterprise_constraints
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
# isort: off
from ._constraints.required_skill_cost import RequiredSkillCost
from ._constraints.squared_makespan_cost import SquaredMakespanCost
from ._constraints.critical_priority_task_end_time_cost import CriticalPriorityTaskEndTimeCost
from ._constraints.major_priority_task_end_time_cost import MajorPriorityTaskEndTimeCost
from ._constraints.minor_priority_task_end_time_cost import MinorPriorityTaskEndTimeCost
from ._constraints.unassigned_tasks_cost import UnassignedTasksCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.employee_workload_balance_cost import EmployeeWorkloadBalanceCost
from ._constraints.preferred_employee_cost import PreferredEmployeeCost
from ._constraints.forbidden_employee_cost import ForbiddenEmployeeCost
from ._constraints.task_deadline_cost import TaskDeadlineCost
from ._constraints.max_tasks_per_employee_cost import MaxTasksPerEmployeeCost
from ._constraints.task_group_split_cost import TaskGroupSplitCost
from ._constraints.task_precedence_cost import TaskPrecedenceCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "Constraint",
    "CriticalPriorityTaskEndTimeCost",
    "DisruptionCost",
    "EmployeeWorkloadBalanceCost",
    "ForbiddenEmployeeCost",
    "Level",
    "MajorPriorityTaskEndTimeCost",
    "MaxTasksPerEmployeeCost",
    "MinorPriorityTaskEndTimeCost",
    "PreferredEmployeeCost",
    "RequiredSkillCost",
    "Score",
    "SquaredMakespanCost",
    "TaskDeadlineCost",
    "TaskGroupSplitCost",
    "TaskPrecedenceCost",
    "UnassignedTasksCost",
    "critical_priority_task_end_time_cost",
    "disruption_cost",
    "employee_workload_balance_cost",
    "enterprise_constraints",
    "forbidden_employee_cost",
    "get_constraints",
    "major_priority_task_end_time_cost",
    "max_tasks_per_employee_cost",
    "minor_priority_task_end_time_cost",
    "preferred_employee_cost",
    "required_skill_cost",
    "score",
    "squared_makespan_cost",
    "task_deadline_cost",
    "task_group_split_cost",
    "task_precedence_cost",
    "unassigned_tasks_cost",
]


#: Ready-made default instances (``required_skill_cost`` is ``RequiredSkillCost()``).
required_skill_cost = RequiredSkillCost()
squared_makespan_cost = SquaredMakespanCost()
critical_priority_task_end_time_cost = CriticalPriorityTaskEndTimeCost()
major_priority_task_end_time_cost = MajorPriorityTaskEndTimeCost()
minor_priority_task_end_time_cost = MinorPriorityTaskEndTimeCost()
unassigned_tasks_cost = UnassignedTasksCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

# The default set, in list_constraints() order.
_DEFAULTS = (
    required_skill_cost,
    squared_makespan_cost,
    critical_priority_task_end_time_cost,
    major_priority_task_end_time_cost,
    minor_priority_task_end_time_cost,
    unassigned_tasks_cost,
)


# The Enterprise edition's constraints, solved on the optimaru API. This engine checks their parameters and
# raises optimaru.EnterpriseOnlyError when asked to score one.


employee_workload_balance_cost = EmployeeWorkloadBalanceCost()
preferred_employee_cost = PreferredEmployeeCost()
forbidden_employee_cost = ForbiddenEmployeeCost()
task_deadline_cost = TaskDeadlineCost()
max_tasks_per_employee_cost = MaxTasksPerEmployeeCost()
task_group_split_cost = TaskGroupSplitCost()
task_precedence_cost = TaskPrecedenceCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case, one ready-made instance each.

    An Enterprise account solves them on the optimaru API; this engine raises `optimaru.EnterpriseOnlyError` for
    them.
    """
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """The cost function to solve with: the default constraints, or the list given.

    Only the listed constraints are scored, one named several times once per pick. An empty list raises
    ValueError. For example::

        get_constraints([RequiredSkillCost(), SquaredMakespanCost(weight=10)])
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `ta.constraint_costs(solution)` returns. Fetch it once and rescore it with other weights::

        raw = ta.constraint_costs(solution)
        score(raw)                     # default set
        score(raw, [RequiredSkillCost(), SquaredMakespanCost(weight=10)])
        score(raw, [MinorPriorityTaskEndTimeCost(), MinorPriorityTaskEndTimeCost(exponent=2, offset=60)])

    The result equals the engine's: each unit contributes ``weight * shape(cost, exponent, offset, clip)``, hard
    and medium contributions rounded per unit. Only the listed constraints are scored (None = the defaults).
    Unknown names raise ValueError. It is the engine-level (hard, soft): ``hard * 10^9 + soft0`` and, at the
    default weights, ``soft1 * 10^7 + soft2``.
    """
    return score_costs(costs, get_constraints(constraints))
