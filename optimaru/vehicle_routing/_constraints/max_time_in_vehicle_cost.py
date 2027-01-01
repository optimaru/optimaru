from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxTimeInVehicleCost(EnterpriseConstraint):
    """Enterprise: goods that ride too long before they are delivered. Default: hard, weight 1."""

    name = "max_time_in_vehicle_cost"
    label_en = "Time on board"
    label_ko = "적재 후 경과 시간"
    description_en = (
        "Seconds a visit's goods spend on the vehicle beyond their limit (max_seconds for every visit, or "
        "per_visit), for perishable or chilled loads. The time runs from when the goods were loaded (the "
        "route's departure, the departure from the last reload stop before the visit, or from the visit that "
        "picked them up on the route) to the start of the visit's service. One unit of cost is one second "
        "over; 0 means every load is delivered in time."
    )
    description_ko = (
        "방문의 짐이 차에 실려 있던 시간이 한도(모든 방문에 max_seconds, 또는 per_visit)를 넘은 시간(초)입니다. "
        "신선·냉장 화물에 씁니다. 시간은 짐을 실은 때(경로 출발, 그 방문 앞의 마지막 재적재 지점 출발, 또는 경로에서 "
        "그 짐을 수거한 방문의 출발)부터 방문의 서비스 시작까지 계산합니다. 초과한 1초가 비용 1이며, 0이면 모든 짐이 "
        "제때 배송됩니다."
    )
    kinds = {"max_seconds": "amount", "per_visit": "index_numbers"}
    default_level = "hard"
    max_seconds: float | None = None  # None = only the visits in per_visit have a limit
    per_visit: tuple[tuple[int, float], ...] = ()  # (visit, seconds)
