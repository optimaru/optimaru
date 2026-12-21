from ..._constraint import Constraint


class MaxStopsCost(Constraint):
    """Visits per vehicle above ``Vehicle.max_stops``. Default: hard, weight 1."""

    name = "max_stops_cost"
    label_en = "Maximum stops"
    label_ko = "최대 방문 수"
    description_en = (
        "Visits on a route above the vehicle's `max_stops`. One unit of cost is one visit over the "
        "cap; 0 means every vehicle is within its cap or has none."
    )
    description_ko = (
        "차량이 맡은 방문지 수가 `max_stops`를 넘는 만큼을 더합니다. 넘은 방문 1회가 비용 1이며, 0이면 "
        "모든 차량이 한도 안에 있거나 한도가 없습니다."
    )
