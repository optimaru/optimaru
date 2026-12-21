from ..._constraint import Constraint


class MaxEndTimeCost(Constraint):
    """Minutes (rounded up) by which a visit's service ends after its time window. Default: hard, weight 1.

    Measured from **arrival** + service duration, not service start. A visit with several
    windows (``time_windows``) is late against the last when its arrival meets no window's end.
    The vehicle's own end time is `VehicleMaxEndTimeCost`."""

    name = "max_end_time_cost"
    label_en = "Time window end"
    label_ko = "시간창 마감"
    description_en = (
        "Minutes, rounded up, by which a visit's service (arrival + service duration) finishes after "
        "its time window closes (`max_end_time`, or with several `time_windows` the last one's end "
        "when it meets none). One unit of cost is one late minute at one visit; 0 means every visit "
        "finishes in time."
    )
    description_ko = (
        "방문지의 서비스 종료 시각(도착 시각 + 서비스 시간)이 시간창 마감(`max_end_time`, 시간창이 "
        "여럿(`time_windows`)이면 어느 시간창에도 맞추지 못했을 때 마지막 시간창의 마감)을 넘은 시간을 "
        "분 단위로 올림해 더합니다. 한 방문지에서 늦은 1분이 비용 1이며, 0이면 모든 방문지가 제시간에 "
        "끝납니다."
    )
