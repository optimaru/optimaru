from ..._constraint import Constraint


class EnclosingCircleRadiusCost(Constraint):
    """Radius (meters) of the minimum circle enclosing a route's visits. Default: soft, weight 0 (opt-in).

    Unlike ``max_route_radius_cost``, which measures from the start depot, no depot is
    not one of the circle's points. Give it a weight to prefer compact routes."""

    name = "enclosing_circle_radius_cost"
    label_en = "Enclosing circle radius"
    label_ko = "방문지를 감싸는 원의 반지름"
    description_en = (
        "Radius in meters of the smallest circle enclosing each route's visits (the depots excluded), "
        "to prefer compact routes. One unit of cost is one meter; 0 for a route with fewer than two "
        "visits. Opt-in: the default weight is 0."
    )
    description_ko = (
        "경로마다 방문지(차고지 제외)를 모두 담는 가장 작은 원의 반지름(미터)을 더해, 방문지가 좁은 "
        "범위에 모인 경로를 선호하게 합니다. 1미터가 비용 1이며, 방문지가 둘 미만인 경로는 0입니다. 기본 "
        "가중치가 0이므로 쓰려면 가중치를 직접 지정해야 합니다."
    )
