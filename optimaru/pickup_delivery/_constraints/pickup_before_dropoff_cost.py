from ..._constraint import Constraint


class PickupBeforeDropoffCost(Constraint):
    """Requests whose dropoff precedes the pickup on the same route. Default: hard, weight 1000.

    Only looks at both nodes on the same vehicle — split cases are valued by
    `same_vehicle_cost`. Structural on the CP-SAT reference (hard only)."""

    name = "pickup_before_dropoff_cost"
    label_en = "Pickup before dropoff"
    label_ko = "픽업 후 하차"
    description_en = (
        "Requests whose dropoff comes before their pickup on the same route. One unit of cost is one "
        "reversed request; 0 means every pickup precedes its dropoff."
    )
    description_ko = (
        "같은 경로에서 하차가 픽업보다 앞에 놓인 요청을 셉니다. 순서가 뒤바뀐 요청 하나가 비용 1이며, "
        "0이면 모든 픽업이 하차보다 먼저입니다."
    )
