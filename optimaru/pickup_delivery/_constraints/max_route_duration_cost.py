from ..._constraint import Constraint


class MaxRouteDurationCost(Constraint):
    """Seconds of vehicle working time, waits and service included, above the limit. Default: hard, weight 1."""

    name = "max_route_duration_cost"
    label_en = "Maximum route duration"
    label_ko = "최대 경로 소요 시간"
    description_en = (
        "Seconds by which a route's duration (departure to route end, waiting and service included; "
        "the leg to the `end_depot` when there is one) exceeds the vehicle's `max_route_duration`. "
        "One unit of cost is one second over the limit; 0 means every route is within its limit or has none."
    )
    description_ko = (
        "출발부터 경로가 끝날 때까지 걸린 시간(대기와 서비스 포함, 도착 차고지(`end_depot`)가 있으면 그곳까지)이 "
        "차량의 `max_route_duration`을 넘는 시간(초)을 더합니다. 넘은 1초가 비용 1이며, 0이면 모든 경로가 한도 "
        "안에 있거나 한도가 없습니다."
    )
