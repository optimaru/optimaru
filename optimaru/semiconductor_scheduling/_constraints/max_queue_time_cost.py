from ..._constraint import Constraint


class MaxQueueTimeCost(Constraint):
    """Waiting time beyond a route step's maximum queue time. Default: hard, weight 1."""

    name = "max_queue_time_cost"
    label_en = "Maximum queue time"
    label_ko = "최대 대기 시간"
    description_en = (
        "After every route step with a maximum queue time, the wait before the next step starts beyond that "
        "limit. One unit is one time unit of excess waiting; 0 means every lot moves on in time."
    )
    description_ko = (
        "최대 대기 시간이 정해진 공정마다, 다음 공정이 시작되기까지 기다린 시간 중 한도를 넘는 부분을 더합니다. "
        "초과 대기 시간 1단위가 비용 1이며, 0이면 모든 로트가 제때 다음 공정으로 넘어갑니다."
    )
