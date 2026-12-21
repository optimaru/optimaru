from ..._constraint import Constraint


class AfterIdealEndTimeCost(Constraint):
    """Minutes by which a job passes its ideal end time. Default: medium, weight 1 (medium units).

    Missing the ideal time is a cost; missing `max_end_time_cost` is a violation —
    that is why the shape is the same but the level differs. The domain folds medium
    into the engine soft level as ``medium * 10^10``; the fold belongs to the domain
    (every ``constraint_costs()`` entry carries it as ``medium_fold``), so the weight
    carries no 10^10 factor."""

    name = "after_ideal_end_time_cost"
    label_en = "Job past its ideal end time"
    label_ko = "이상적 종료 시각 초과"
    description_en = (
        "Minutes by which an assigned job ends after its ideal end time (ideal_end_time), summed "
        "over the jobs of every line. One unit of cost is one minute past the ideal end; 0 means "
        "every assigned job ends by its ideal time."
    )
    description_ko = (
        "라인에 배정된 작업이 이상적인 종료 시각(ideal_end_time)보다 늦게 끝난 시간(분)을 모든 라인에 걸쳐 "
        "더합니다. 1분 늦을 때마다 비용 1이며, 0이면 배정된 모든 작업이 이상적인 종료 시각까지 끝납니다."
    )
