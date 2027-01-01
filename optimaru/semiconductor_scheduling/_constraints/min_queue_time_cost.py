from ..._constraint import Constraint


class MinQueueTimeCost(Constraint):
    """Minimum hold time missing between consecutive route steps. Default: hard, weight 1."""

    name = "min_queue_time_cost"
    label_en = "Minimum queue time"
    label_ko = "최소 대기 시간"
    description_en = (
        "After every route step, the part of its minimum hold time that the lot did not wait before the next "
        "step started (with no minimum, an overlap of the two steps counts too). One unit is one time unit "
        "short; 0 means every hold time is respected."
    )
    description_ko = (
        "공정마다 다음 공정 시작 전에 채우지 못한 최소 대기 시간을 더합니다(최소 대기가 없어도 두 공정이 겹치면 그만큼 "
        "더합니다). 모자란 대기 시간 1단위가 비용 1이며, 0이면 모든 대기 시간이 지켜집니다."
    )
