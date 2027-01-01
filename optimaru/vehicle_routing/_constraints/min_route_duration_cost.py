from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MinRouteDurationCost(EnterpriseConstraint):
    """Enterprise: routes shorter than the guaranteed working time. Default: soft, weight 1."""

    name = "min_route_duration_cost"
    label_en = "Minimum route duration"
    label_ko = "최소 근무 시간"
    description_en = (
        "Seconds a route's duration (from the vehicle's departure to the end of its route) falls short of the "
        "minimum: min_seconds for every vehicle, or per_vehicle, such as guaranteed paid hours. With used_only "
        "(the default) a vehicle with no visit is not counted; without it an idle vehicle is short of its "
        "whole minimum. One unit of cost is one second short; 0 means every counted vehicle works its minimum."
    )
    description_ko = (
        "경로 시간(차량 출발부터 경로 종료까지)이 최소치(모든 차량에 min_seconds, 또는 per_vehicle)에 모자란 "
        "시간(초)입니다. 기사에게 근무 시간을 보장해야 할 때 씁니다. used_only(기본)면 방문이 없는 차량은 제외하고, "
        "끄면 쉬는 차량은 최소치 전체가 모자란 것으로 계산합니다. 모자란 1초가 비용 1이며, 0이면 대상 차량이 모두 최소 "
        "시간을 채웁니다."
    )
    kinds = {"min_seconds": "amount", "per_vehicle": "index_numbers", "used_only": "flag"}
    min_seconds: float | None = None  # None = only the vehicles in per_vehicle have a minimum
    per_vehicle: tuple[tuple[int, float], ...] = ()
    used_only: bool = True
