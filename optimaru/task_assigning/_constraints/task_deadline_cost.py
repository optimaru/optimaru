from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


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
        "작업이 deadlines의 마감(일정과 같은 기준의 분) 뒤에 끝난 시간(분)입니다. 고객과 약속한 처리 기한이 있을 때 "
        "씁니다. 1분 지연이 비용 1이며, 0이면 지정한 작업이 모두 제때 끝납니다."
    )
    kinds = {"deadlines": "index_numbers"}
    deadlines: tuple[tuple[int, float], ...] = ()  # (task, minute)
