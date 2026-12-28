from ..._constraint import Constraint


class MajorPriorityTaskEndTimeCost(Constraint):
    """End times of the MAJOR tasks, in minutes. Default: soft, weight 2."""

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
