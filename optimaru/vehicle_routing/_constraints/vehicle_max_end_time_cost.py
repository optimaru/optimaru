from ..._constraint import Constraint


class VehicleMaxEndTimeCost(Constraint):
    """Seconds by which the route end passes ``Vehicle.max_end_time``. Default: hard, weight 1.

    A visit's own time window is `MaxEndTimeCost`."""

    name = "vehicle_max_end_time_cost"
    label_en = "Vehicle end time"
    label_ko = "차량 운행 종료 시각"
    description_en = (
        "Seconds by which a route ends (the last visit's departure, or the arrival at the "
        "`end_depot` when there is one) after the vehicle's `max_end_time`. One unit of cost is one second late; "
        "0 means every vehicle finishes in time or has no end time."
    )
    description_ko = (
        "경로가 끝나는 시각(마지막 방문지를 떠나는 시각, 도착 차고지(`end_depot`)가 있으면 그곳에 "
        "도착한 시각)이 차량의 `max_end_time`을 넘은 시간(초)을 더합니다. 늦은 1초가 비용 1이며, 0이면 "
        "모든 차량이 제시간에 끝나거나 종료 시각 제한이 없습니다."
    )
