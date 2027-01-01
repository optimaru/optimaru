from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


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
        "pairs의 (먼저, 나중) 쌍마다, 나중 작업이 먼저 작업이 끝나기 전에 시작한 시간(분)입니다. 두 작업의 담당자가 "
        "달라도 적용합니다. 보충이 끝나야 시작하는 피킹이나 수리 뒤에 하는 검사 같은 경우에 씁니다. 배정되지 않은 "
        "작업이 있는 쌍은 제외합니다. 1분 일찍 시작할 때마다 비용 1이며, 0이면 지정한 작업이 모두 선행 작업이 "
        "끝난 뒤에 시작합니다."
    )
    kinds = {"pairs": "index_pairs"}
    default_level = "hard"
    pairs: tuple[tuple[int, int], ...] = ()  # (before, after): positions in solution.tasks
