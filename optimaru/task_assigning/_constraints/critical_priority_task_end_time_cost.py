from ..._constraint import Constraint


class CriticalPriorityTaskEndTimeCost(Constraint):
    """End times of the CRITICAL tasks, in minutes. Default: soft, weight 4."""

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
