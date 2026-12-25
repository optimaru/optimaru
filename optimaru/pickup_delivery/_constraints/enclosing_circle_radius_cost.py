from ..._constraint import Constraint


class EnclosingCircleRadiusCost(Constraint):
    """Radius (meters) of the minimum enclosing circle of a route's stops. Default: soft, weight 0 (opt-in).

    The depots are excluded; give it a weight to prefer compact routes."""

    name = "enclosing_circle_radius_cost"
    label_en = "Enclosing circle radius"
    label_ko = "정차지를 감싸는 원의 반지름"
    description_en = (
        "Radius in meters of the smallest circle enclosing each route's stops (depots excluded), to "
        "prefer compact routes. One unit of cost is one meter; 0 for a route with fewer than two stops. "
        "Opt-in: the default weight is 0."
    )
    description_ko = (
        "경로마다 정차지(차고지 제외)를 모두 담는 가장 작은 원의 반지름(미터)을 더해, 좁은 범위에 모인 "
        "경로를 선호하게 합니다. 1미터가 비용 1이며, 정차지가 둘 미만인 경로는 0입니다. 기본 가중치가 "
        "0이므로 가중치를 주어야 점수에 반영됩니다."
    )
