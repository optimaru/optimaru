from ..._constraint import Constraint


class UnassignedRequestsCost(Constraint):
    """Service minutes of requests with **neither** node assigned. Default: medium, weight 1.

    Dropping a long job hurts more than dropping a short one, and every request left out
    costs 1 at least, so one whose stops have no service time is not free to drop. Half-assigned
    requests are not counted here — `paired_request_cost` values them at the hard
    level. The weight is in medium units; the domain folds the medium level into
    the engine soft level as `medium * 10^9`."""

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
        "`paired_request_cost`가 셉니다."
    )
