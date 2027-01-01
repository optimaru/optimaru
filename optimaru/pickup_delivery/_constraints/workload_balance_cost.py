from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class WorkloadBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of one measure of work across the vehicles. Default: soft, weight 1."""

    name = "workload_balance_cost"
    label_en = "Workload balance"
    label_ko = "업무량 균형"
    description_en = (
        "The gap between the busiest and the least busy counted vehicle, in the chosen measure: route duration "
        "or driving time (seconds), driving distance (meters), stops, or requests. One unit of cost is one unit "
        "of that measure; 0 means every counted vehicle does the same amount of work."
    )
    description_ko = (
        "대상 차량 가운데 가장 바쁜 차량과 가장 한가한 차량의 차이입니다. 비교 기준은 경로 시간, 운전 시간(초), 운전 "
        "거리(미터), 정차 수, 요청 수 가운데 하나를 선택합니다. 선택한 기준의 1이 비용 1이며, 0이면 대상 차량의 "
        "업무량이 모두 같습니다."
    )
    kinds = {
        "measure": ("route_duration", "travel_time", "travel_distance", "stops", "requests"),
        "vehicles": "indices",
        "used_only": "flag",
    }
    measure: str = "route_duration"
    vehicles: tuple[int, ...] | None = None  # positions in plan.vehicles; None = every vehicle
    used_only: bool = True  # leave out the vehicles that serve no request
