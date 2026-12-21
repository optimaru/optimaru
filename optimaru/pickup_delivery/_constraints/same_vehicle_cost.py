from ..._constraint import Constraint


class SameVehicleCost(Constraint):
    """Requests whose pickup and dropoff ride on **different** vehicles. Default: hard, weight 1000.

    Nobody hands goods over midway, so both nodes must travel together.
    Silent when only one or neither is assigned — `paired_request_cost` and
    `unassigned_requests_cost` value those. Structural on the CP-SAT reference (hard only)."""

    name = "same_vehicle_cost"
    label_en = "Same vehicle"
    label_ko = "같은 차량"
    description_en = (
        "Requests whose pickup and dropoff ride on different vehicles. One unit of cost is one split "
        "request; 0 means every routed request stays on one vehicle."
    )
    description_ko = (
        "픽업과 하차가 서로 다른 차량에 배정된 요청을 셉니다. 나뉜 요청 하나가 비용 1이며, 0이면 배정된 "
        "모든 요청의 픽업과 하차가 같은 차량에 있습니다."
    )
