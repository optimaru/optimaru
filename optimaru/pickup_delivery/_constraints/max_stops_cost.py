from ..._constraint import Constraint


class MaxStopsCost(Constraint):
    """Pickup/dropoff stops per vehicle above the limit. Default: hard, weight 1."""

    name = "max_stops_cost"
    label_en = "Maximum stops"
    label_ko = "최대 정차 수"
    description_en = (
        "Pickup and dropoff stops above the vehicle's `max_stops` (a request counts as two). One unit "
        "of cost is one stop over the cap; 0 means every vehicle is within its cap. The JSON model "
        "defaults `max_stops` to 20; 0 lifts the cap."
    )
    description_ko = (
        "차량의 픽업·하차 정차 수가 `max_stops`를 넘는 만큼을 더합니다(요청 하나는 정차 두 번). 넘은 정차 "
        "1회가 비용 1이며, 0이면 모든 차량이 한도 안에 있습니다. JSON 모델의 `max_stops` 기본값은 20이고, "
        "0이면 한도가 없습니다."
    )
