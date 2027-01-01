from ..._constraint import Constraint


class UnassignedRequestsCost(Constraint):
    """Service minutes of the requests with **neither** stop on a route, at least 1 each, one total. Default:
    medium, weight 1.

    A request with one stop on a route is `PairedRequestCost`.
    """

    name = "unassigned_requests_cost"
    label_en = "Unassigned requests"
    label_ko = "미배정 요청"
    description_en = (
        "Service minutes (pickup plus dropoff, rounded down, 1 per request at least) of the requests "
        "left entirely unrouted, on the medium level. One unit of cost is one minute; 0 means no "
        "request is left out. A "
        "half-routed request is counted by `paired_request_cost` instead."
    )
    description_ko = (
        "경로에 전혀 들어가지 않은 요청의 서비스 시간(픽업과 하차 합, 분 단위 내림, 요청마다 최소 1)을 "
        "미디엄 수준에서 더합니다. 1분이 비용 1이며, 0이면 빠진 요청이 없습니다. 반쪽만 배정된 요청은 "
        "`paired_request_cost`에서 계산합니다."
    )
