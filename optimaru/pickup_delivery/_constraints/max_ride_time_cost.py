from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxRideTimeCost(EnterpriseConstraint):
    """Enterprise: time a load spends on board beyond its limit. Default: hard, weight 1."""

    name = "max_ride_time_cost"
    label_en = "Maximum ride time"
    label_ko = "최대 탑승 시간"
    description_en = (
        "Seconds a request spends on board, from its pickup to its dropoff, beyond the limit: max_seconds, or "
        "max_detour_ratio times the direct driving time between the two stops, whichever is smaller when both "
        "are set. For passengers, fresh food and other loads that must not ride around. One unit of cost is one "
        "second over; 0 means every request arrives within its limit."
    )
    description_ko = (
        "요청이 픽업부터 하차까지 차에 머문 시간 가운데 한도를 넘긴 시간(초)입니다. 한도는 max_seconds, 또는 두 지점 "
        "사이 직행 운전 시간의 max_detour_ratio배이며, 둘 다 주면 작은 쪽입니다. 승객이나 신선 식품처럼 차에 오래 "
        "머물면 안 되는 요청에 씁니다. 초과한 1초가 비용 1이며, 0이면 모든 요청이 한도 안에 도착합니다."
    )
    kinds = {"max_seconds": "amount", "max_detour_ratio": "positive"}
    default_level = "hard"
    max_seconds: float | None = None
    max_detour_ratio: float | None = None
