"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`ta.solve(solution)`) enables all six constraints at their default
weights. This module is the alternative path next to it: pick constraints, change weights,
change levels, shape the cost, and pass the list to `solve(solution, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.task_assigning as ta
    from optimaru.task_assigning.constraints import (
        RequiredSkillCost, SquaredMakespanCost, UnassignedTasksCost, get_constraints,
    )

    ta.solve(solution, constraints=get_constraints())           # the defaults as-is
    ta.solve(solution, constraints=[                             # picked
        RequiredSkillCost(), UnassignedTasksCost(), SquaredMakespanCost(weight=10),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``required_skill_cost``
is ``RequiredSkillCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost, in units of its level.
               ``None`` = the C++ component default (``ta.constraint_info()``
               lists them).
- ``level``    ``None`` = the default level, otherwise a ``Level`` or its name
               (``Level.MEDIUM`` or ``"medium"``). Any flippable constraint may
               take any of the three levels.
               ``UnassignedTasksCost`` is the one **medium** constraint by default
               (soft[0], folded into the engine's hard level BELOW the
               missing skills: ``engine.hard = hard * 10^9 + medium``): ``level="hard"`` charges one hard unit
               (10^9 engine-hard units) per unassigned task, ``level="soft"`` one
               soft unit per unassigned task, and a ``weight`` is in units of the level in effect.
               A constraint moved onto medium counts in that below-hard level too,
               rounded per unit like a hard one.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| **
               exponent``, per employee for the unit constraints and on the total
               for the global ``UnassignedTasksCost``. 2.0 = squared, so
               concentrated violations grow much costlier.
- ``offset``   (keyword) shifts that shaping, at the same granularity; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``max(0, c - offset) ** exponent``; ``False`` shapes
               ``c - offset`` as it is, so an employee below the offset — an idle
               one (cost 0) included — lowers the penalty. With an offset it is
               refused on hard (``RequiredSkillCost`` by default) and on medium
               (``UnassignedTasksCost`` by default), since medium folds below
               hard here and so counts toward the hard score, and hard 0 must
               mean no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs and the picks add up. The critical end times per employee, plus the
square of the part beyond 120 minutes::

    ta.solve(solution, constraints=[
        *get_constraints(),
        CriticalPriorityTaskEndTimeCost(exponent=2, offset=120),
    ])

``ta.constraint_costs(solution, picks)`` keys the second pick
``"critical_priority_task_end_time_cost#2"``.

This domain scores four score levels (hard[0], soft[0..2]) on the engine's
three: hard (``required_skill_cost``), medium (``unassigned_tasks_cost``) and soft
(the other four). soft[1] and soft[2] share the soft level; the default weight 10^7 of
``squared_makespan_cost`` is what keeps the makespan term above the priority end
times, so a weight you pass is a share within the same level (see `cpp/ta/model/domain.hpp`).

Names (`name`) are the C++ component names in snake_case
(``RequiredSkillCost`` -> ``required_skill_cost``). The core derives them
mechanically, so there is no hand-maintained alias table — check them with
`ta.list_constraints()`. Module-level instance names use the same snake_case,
so they match the strings `list_constraints()` prints.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import EnterpriseConstraint as EnterpriseConstraint
from .._constraint import ListDisruption as ListDisruption
from .._constraint import enterprise_constraints as _enterprise_constraints

# The spec classes, one per file, in definition order: the order of the reference docs.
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

# The default set, in list_constraints() order (unit constraints first, the global after).
_DEFAULTS = (
    required_skill_cost,
    squared_makespan_cost,
    critical_priority_task_end_time_cost,
    major_priority_task_end_time_cost,
    minor_priority_task_end_time_cost,
    unassigned_tasks_cost,
)


# ---------------------------------------------------------------------------
# Enterprise edition constraints
# ---------------------------------------------------------------------------
# Declared here so that code can name them, check their parameters and send them to the
# optimaru API. This engine does not score them: a local solve, constraint_costs() or
# score() with one of them raises optimaru.EnterpriseOnlyError (EnterpriseConstraint in
# optimaru/_constraint.py). They are not part of get_constraints().


employee_workload_balance_cost = EmployeeWorkloadBalanceCost()
preferred_employee_cost = PreferredEmployeeCost()
forbidden_employee_cost = ForbiddenEmployeeCost()
task_deadline_cost = TaskDeadlineCost()
max_tasks_per_employee_cost = MaxTasksPerEmployeeCost()
task_group_split_cost = TaskGroupSplitCost()
task_precedence_cost = TaskPrecedenceCost()


def enterprise_constraints() -> list[Constraint]:
    """The Enterprise edition's constraints of this use case: one ready-made instance each.

    They are named and checked here and solved on the optimaru API by an account with the
    Enterprise edition; this engine raises `optimaru.EnterpriseOnlyError` for them."""
    return _enterprise_constraints(globals())


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all six default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([RequiredSkillCost(), SquaredMakespanCost(weight=10)])

    Same contract as the C++ applyConstraints: an empty list is an error (pass None
    for the defaults); a constraint named several times is scored once per pick,
    each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `ta.constraint_costs(solution)` returns: per constraint, the
    **raw** cost of each unit (before weight, exponent, offset and level rounding),
    its default weight and level, and the domain's medium fold (on every entry).
    Fetch it once and rescore with different weights without re-solving::

        raw = ta.constraint_costs(solution)
        score(raw)                     # default set
        score(raw, [RequiredSkillCost(), SquaredMakespanCost(weight=10)])
        score(raw, [MinorPriorityTaskEndTimeCost(), MinorPriorityTaskEndTimeCost(exponent=2, offset=60)])

    No solver and no search are involved. The arithmetic matches the engine —
    each unit contributes ``weight * shape(cost, exponent, offset, clip)`` (a second
    pick of a constraint reads the same raw costs with its own knobs), hard and medium
    contributions are **rounded per unit** before summing, and the medium level
    folds below hard: ``hard * 10^9 + medium`` (even when no medium constraint is
    picked).

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError.

    The returned value is the **engine-level** (hard, soft): the hard level carries
    ``hard * 10^9 + soft0`` and the soft level ``soft1 * 10^7 + soft2`` at the default
    weights, so to compare with the split levels of `solution.score`, fold the same way first.
    """
    return score_costs(costs, get_constraints(constraints))
