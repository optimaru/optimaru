from ..._constraint import Constraint


class MaxTravelTimeCost(Constraint):
    """Seconds of driving above ``Vehicle.max_travel_time``. Default: hard, weight 1."""

    name = "max_travel_time_cost"
    label_en = "Maximum travel time"
    label_ko = "최대 운행 시간"
    description_en = (
        "Driving seconds above the vehicle's `max_travel_time` (the leg to the `end_depot` counts when "
        "there is one). One unit of cost is one second over the limit; 0 means every vehicle "
        "is within its limit or has none."
    )
    description_ko = (
        "차량의 운행 시간이 `max_travel_time`을 넘은 시간(초)을 더합니다. 도착 차고지(`end_depot`)가 "
        "있으면 그곳까지의 구간도 포함합니다. 한도를 넘은 1초가 비용 1이며, 0이면 모든 차량이 "
        "한도 안에 있거나 한도가 없습니다."
    )
