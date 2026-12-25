from ..._constraint import Constraint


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
        "우선순위가 MINOR인 작업마다 끝나는 시각(분)을 모두 더합니다. CRITICAL과 MAJOR 작업의 종료 시각에는 각각 "
        "이보다 네 배, 두 배 큰 가중치를 둡니다. 1분이 비용 1이며, 0이면 배정된 MINOR 작업이 없습니다."
    )
