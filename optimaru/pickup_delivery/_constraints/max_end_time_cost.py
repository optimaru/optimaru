from ..._constraint import Constraint


class MaxEndTimeCost(Constraint):
    """Minutes (rounded up) by which a stop's service ends after its time window. Default: hard, weight 1.

    It uses **arrival time + service duration** against the stop's `max_end_time`.
    The vehicle's own end of shift is `VehicleMaxEndTimeCost`."""

    name = "max_end_time_cost"
    label_en = "Time window end"
    label_ko = "시간창 마감"
    description_en = (
        "Minutes, rounded up, by which a stop's service (arrival + service duration) finishes after "
        "its time window closes (`max_end_time`). One unit of cost is one late minute at one stop; "
        "0 means every stop finishes in time."
    )
    description_ko = (
        "정차지의 서비스 종료 시각(도착 시각 + 서비스 시간)이 시간창 마감(`max_end_time`)보다 늦은 "
        "시간을 분 단위로 올림해 더합니다. 한 정차지에서 늦은 1분이 비용 1이며, 0이면 모든 정차지의 "
        "서비스가 제시간에 끝납니다."
    )
