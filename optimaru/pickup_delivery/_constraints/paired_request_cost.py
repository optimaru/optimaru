from ..._constraint import Constraint


class PairedRequestCost(Constraint):
    """Requests with only one node on a route. Default: hard, weight 1000.

    Half a delivery is worse than none — goods get loaded and never dropped off,
    or dropped off from nowhere. Structural on the CP-SAT reference (hard only)."""

    name = "paired_request_cost"
    label_en = "Paired request"
    label_ko = "요청 짝 맞춤"
    description_en = (
        "Requests with only one of their pickup and dropoff routed. One unit of cost is one "
        "half-routed request; 0 means every request is routed whole or not at all."
    )
    description_ko = (
        "픽업과 하차 가운데 하나만 경로에 들어간 요청을 셉니다. 반쪽만 배정된 요청 하나가 비용 1이며, "
        "0이면 모든 요청의 픽업과 하차가 함께 배정되거나 함께 빠져 있습니다."
    )
