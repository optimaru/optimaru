from ..._constraint import Constraint


class MaxEndTimeCost(Constraint):
    """Minutes by which a job passes the end time it must not miss. Default: hard, weight 1.

    Unassigned jobs are silent here — `unassigned_jobs_cost` prices them."""

    name = "max_end_time_cost"
    label_en = "Job past its latest end time"
    label_ko = "최종 마감 시각 초과"
    description_en = (
        "Minutes by which an assigned job ends after its latest allowed end time (max_end_time), "
        "summed over the jobs of every line. One unit of cost is one minute late; 0 means every "
        "assigned job ends by its deadline. Jobs on no line are not counted here."
    )
    description_ko = (
        "라인에 배정된 작업이 최종 마감 시각(max_end_time)보다 늦게 끝난 시간(분)을 모든 라인에 걸쳐 더합니다. "
        "1분 늦을 때마다 비용 1이며, 0이면 배정된 모든 작업이 최종 마감 시각까지 끝납니다. "
        "라인에 배정되지 않은 작업은 여기서 세지 않습니다."
    )
