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

from dataclasses import dataclass

from .._constraint import Constraint, EnterpriseConstraint, Level, ListDisruption, Score, score_costs, select
from .._constraint import enterprise_constraints as _enterprise_constraints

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


class RequiredSkillCost(Constraint):
    """Skills the task type requires that the assigned employee lacks. Default: hard, weight 1.

    hard[0]; the domain's below-hard fold puts one missing skill 10^9 engine-hard
    units above one unassigned task, so the weight is in plain hard units."""

    name = "required_skill_cost"
    label_en = "Required skills"
    label_ko = "필요 기술"
    description_en = (
        "Required skills of each assigned task's type that its employee does not have, summed over "
        "the employee's tasks (one task can miss several). One unit of cost is one missing skill; "
        "0 means every assigned task is done by a fully skilled employee."
    )
    description_ko = (
        "배정된 작업마다 작업 유형이 요구하는 기술 가운데 담당 직원에게 없는 기술을 모두 셉니다(작업 하나에서 "
        "여러 개가 빠질 수 있습니다). 빠진 기술 1개가 비용 1이며, 0이면 모든 작업을 필요한 기술을 다 갖춘 "
        "직원이 맡습니다."
    )


class SquaredMakespanCost(Constraint):
    """The **square** of each employee's end time. Default: soft, weight 10^7.

    Squaring pushes toward taking work off the busiest employee rather than just
    shrinking the total. An employee without tasks ends at 0 and costs nothing. Level
    soft[1]: the default weight 10^7 keeps it above the priority end-time terms on the
    shared soft level.

    The square lives inside cost() rather than in `exponent` on purpose: the exponent
    shapes each unit's raw cost before the weight; here the square is the constraint's
    own definition, so a caller can still shape it further."""

    name = "squared_makespan_cost"
    label_en = "Squared makespan"
    label_ko = "종료 시각 제곱합"
    description_en = (
        "The square of each employee's end time (the end of the last task on the list, in minutes), "
        "summed over the employees, which spreads work away from the busiest employee. One unit of "
        "cost is one squared minute; 0 means no employee has any task."
    )
    description_ko = (
        "직원마다 마지막 작업이 끝나는 시각(분)을 제곱해 모두 더하므로, 가장 바쁜 직원의 일을 다른 직원에게 "
        "나누도록 이끕니다. 분 단위 종료 시각을 제곱한 값 1이 비용 1이며, 0이면 어느 직원에게도 작업이 "
        "없습니다."
    )


class CriticalPriorityTaskEndTimeCost(Constraint):
    """End time of CRITICAL tasks. Default: soft, weight 4 (4x minor)."""

    name = "critical_priority_task_end_time_cost"
    label_en = "Critical task end times"
    label_ko = "긴급 작업 종료 시각"
    description_en = (
        "The end time (minutes) of every CRITICAL-priority task, summed, so critical work is "
        "scheduled early. One unit of cost is one minute; 0 means no CRITICAL task is assigned."
    )
    description_ko = (
        "우선순위가 CRITICAL인 작업마다 끝나는 시각(분)을 모두 더해 긴급한 작업을 앞당기도록 합니다. 1분이 "
        "비용 1이며, 0이면 배정된 CRITICAL 작업이 없습니다."
    )


class MajorPriorityTaskEndTimeCost(Constraint):
    """End time of MAJOR tasks. Default: soft, weight 2 (2x minor)."""

    name = "major_priority_task_end_time_cost"
    label_en = "Major task end times"
    label_ko = "중요 작업 종료 시각"
    description_en = (
        "The end time (minutes) of every MAJOR-priority task, summed, so major work is scheduled "
        "early. One unit of cost is one minute; 0 means no MAJOR task is assigned."
    )
    description_ko = (
        "우선순위가 MAJOR인 작업마다 끝나는 시각(분)을 모두 더해 중요한 작업을 앞당기도록 합니다. 1분이 "
        "비용 1이며, 0이면 배정된 MAJOR 작업이 없습니다."
    )


class MinorPriorityTaskEndTimeCost(Constraint):
    """End time of MINOR tasks. Default: soft, weight 1 — the baseline of the three priority constraints."""

    name = "minor_priority_task_end_time_cost"
    label_en = "Minor task end times"
    label_ko = "일반 작업 종료 시각"
    description_en = (
        "The end time (minutes) of every MINOR-priority task, summed: the baseline the critical "
        "and major constraints weigh four and two times as heavily. One unit of cost is one minute; 0 "
        "means no MINOR task is assigned."
    )
    description_ko = (
        "우선순위가 MINOR인 작업마다 끝나는 시각(분)을 모두 더합니다. CRITICAL과 MAJOR 규칙은 이 값보다 "
        "각각 네 배, 두 배 무겁게 매깁니다. 1분이 비용 1이며, 0이면 배정된 MINOR 작업이 없습니다."
    )


class UnassignedTasksCost(Constraint):
    """Tasks on no employee's list. Default: medium, weight 1.

    soft[0], the domain's medium level: it folds into the engine's hard level
    **below** the missing-skill count (``engine.hard = hard * 10^9 + medium``), which
    dominates it lexicographically. Unassigned tasks belong to no unit, so
    this is a global constraint."""

    name = "unassigned_tasks_cost"
    label_en = "Unassigned tasks"
    label_ko = "미배정 작업"
    description_en = (
        "The number of tasks on no employee's list, on the medium level (below the missing skills, "
        "above every soft term). One unit of cost is one unassigned task; 0 means every task is assigned."
    )
    description_ko = (
        "어느 직원의 목록에도 들어가지 않은 작업의 수를 미디엄 수준에서 셉니다(이 수준은 빠진 기술보다 낮고 "
        "모든 소프트 항목보다 높습니다). 미배정 작업 1개가 비용 1이며, 0이면 모든 작업이 배정된 상태입니다."
    )


class DisruptionCost(ListDisruption):
    """Tasks on another employee than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `TaskAssigningSolutionModel` (or its
    dict), matched by employee and task id: per employee, the tasks its reference queue held that left
    it (to another employee, or unassigned). ``predecessor_weight`` adds that much per task whose
    predecessor in its employee's queue changed (0.0 by default)."""

    description_en = (
        "Tasks assigned to another employee than in the reference plan, or left unassigned, counted at the "
        "employee they left; with predecessor_weight, also that much per task whose predecessor (the task before "
        "it, or the start of the queue) changed. Tasks the reference does not assign never count; 0 means every "
        "employee keeps its reference tasks."
    )
    description_ko = (
        "기준 계획과 다른 직원에게 배정되었거나 미배정으로 남은 작업의 수로, 작업이 떠난 직원에서 "
        "셉니다. predecessor_weight를 주면 바로 앞 작업(또는 작업 목록의 시작)이 바뀐 "
        "작업마다 그만큼 더합니다. 기준 계획에서 배정되지 않은 작업은 세지 않으며, 0이면 모든 직원이 "
        "기준 계획의 작업을 그대로 유지합니다."
    )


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


@dataclass(frozen=True)
class EmployeeWorkloadBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of working time across employees. Default: soft, weight 1."""

    name = "employee_workload_balance_cost"
    label_en = "Workload balance"
    label_ko = "업무량 균형"
    description_en = (
        "The gap between the employee with the most task minutes and the one with the fewest. One unit of cost "
        "is one minute; 0 means everyone works as long."
    )
    description_ko = (
        "작업 시간이 가장 많은 직원과 가장 적은 직원의 차이(분)입니다. 1분이 비용 1이며, 0이면 모두 같은 시간 일합니다."
    )


@dataclass(frozen=True)
class PreferredEmployeeCost(EnterpriseConstraint):
    """Enterprise: tasks not done by their preferred employee. Default: soft, weight 1."""

    name = "preferred_employee_cost"
    label_en = "Preferred employee"
    label_ko = "선호 담당자"
    description_en = (
        "Tasks done by someone other than an employee listed for them in preferred, such as the technician "
        "who knows the site. One unit of cost is one such task; 0 means every listed task goes to a preferred "
        "employee."
    )
    description_ko = (
        "preferred에 적힌 직원이 아닌 사람이 맡은 작업을 셉니다(예: 현장을 잘 아는 기사). 그런 작업 하나가 비용 1이며, "
        "0이면 적은 작업이 모두 선호 담당자에게 갑니다."
    )
    kinds = {"preferred": "index_pairs"}
    preferred: tuple[tuple[int, int], ...] = ()  # (task, employee); a task may list several


@dataclass(frozen=True)
class ForbiddenEmployeeCost(EnterpriseConstraint):
    """Enterprise: tasks done by an employee who must not do them. Default: hard, weight 1."""

    name = "forbidden_employee_cost"
    label_en = "Excluded employee"
    label_ko = "배정 금지 담당자"
    description_en = (
        "Tasks done by an employee listed against them in forbidden, such as a customer who asked not to see "
        "someone again. One unit of cost is one such task; 0 means no task goes to an excluded employee."
    )
    description_ko = (
        "forbidden에 적힌 직원이 맡은 작업을 셉니다(예: 고객이 다시 보지 않기를 요청한 직원). 그런 작업 하나가 비용 1이며, "
        "0이면 어떤 작업도 금지된 직원에게 가지 않습니다."
    )
    kinds = {"forbidden": "index_pairs"}
    default_level = "hard"
    forbidden: tuple[tuple[int, int], ...] = ()  # (task, employee)


@dataclass(frozen=True)
class TaskDeadlineCost(EnterpriseConstraint):
    """Enterprise: minutes a task ends after its deadline. Default: soft, weight 1."""

    name = "task_deadline_cost"
    label_en = "Task deadline"
    label_ko = "작업 마감"
    description_en = (
        "Minutes a task ends after its deadline in deadlines (minutes on the schedule's clock), such as a "
        "service-level agreement. One unit of cost is one minute late; 0 means every listed task ends in time."
    )
    description_ko = (
        "작업이 deadlines의 마감(일정과 같은 기준의 분) 뒤에 끝난 분입니다. 서비스 수준 약속 같은 마감에 씁니다. "
        "1분 지연이 비용 1이며, 0이면 적은 작업이 모두 제때 끝납니다."
    )
    kinds = {"deadlines": "index_numbers"}
    deadlines: tuple[tuple[int, float], ...] = ()  # (task, minute)


@dataclass(frozen=True)
class MaxTasksPerEmployeeCost(EnterpriseConstraint):
    """Enterprise: tasks beyond `value` for one employee. Default: hard, weight 1."""

    name = "max_tasks_per_employee_cost"
    label_en = "Tasks per employee"
    label_ko = "직원당 작업 수"
    description_en = (
        "Tasks an employee holds beyond value. One unit of cost is one task too many; 0 means nobody holds "
        "more than value tasks."
    )
    description_ko = (
        "직원이 value를 넘겨 맡은 작업 수입니다. 초과한 작업 하나가 비용 1이며, 0이면 아무도 value개보다 많은 작업을 "
        "맡지 않습니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 8


@dataclass(frozen=True)
class TaskGroupSplitCost(EnterpriseConstraint):
    """Enterprise: task groups split across employees. Default: soft, weight 1."""

    name = "task_group_split_cost"
    label_en = "Keep task groups together"
    label_ko = "작업 묶음 유지"
    description_en = (
        "For every group in groups (tasks sharing a label, such as the jobs of one site visit), the number of "
        "employees beyond one who work on it. One unit of cost is one extra employee; 0 means every group is "
        "done by one person."
    )
    description_ko = (
        "groups에서 같은 이름을 가진 작업 묶음(예: 한 현장 방문의 작업들)마다 맡은 직원이 한 명을 넘는 수입니다. "
        "추가 직원 한 명이 비용 1이며, 0이면 모든 묶음을 한 사람이 맡습니다."
    )
    kinds = {"groups": "index_labels"}
    groups: tuple[tuple[int, str], ...] = ()  # (task, group)


@dataclass(frozen=True)
class TaskPrecedenceCost(EnterpriseConstraint):
    """Enterprise: a task started before a task it depends on has ended. Default: hard, weight 1."""

    name = "task_precedence_cost"
    label_en = "Task precedence"
    label_ko = "작업 선후 관계"
    description_en = (
        "For every (before, after) pair in pairs, the minutes the `after` task starts before the `before` "
        "task has ended, whoever does them: a pick that waits for a replenishment, or an inspection after a "
        "repair. A pair with an unassigned task is not counted. One unit of cost is one minute of overlap; "
        "0 means every listed task starts after the task it depends on."
    )
    description_ko = (
        "pairs의 (먼저, 나중) 쌍마다, 나중 작업이 먼저 작업이 끝나기 전에 시작한 분입니다. 누가 맡든 같습니다. "
        "보충이 끝나야 하는 피킹이나 수리 뒤의 검사 같은 경우입니다. 배정되지 않은 작업이 있는 쌍은 세지 않습니다. "
        "1분 겹침이 비용 1이며, 0이면 적은 작업이 모두 선행 작업이 끝난 뒤에 시작합니다."
    )
    kinds = {"pairs": "index_pairs"}
    default_level = "hard"
    pairs: tuple[tuple[int, int], ...] = ()  # (before, after): positions in solution.tasks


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
