from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxTrolleyDurationCost(EnterpriseConstraint):
    """Enterprise: tour time beyond a limit per trolley. Default: hard, weight 1."""

    name = "max_trolley_duration_cost"
    label_en = "Maximum tour time"
    label_ko = "최대 순회 시간"
    description_en = (
        "Seconds a trolley's tour takes beyond max_seconds. The tour takes its path length (out from the "
        "parking spot, through its picks and back) divided by speed (distance per second), plus "
        "handling_seconds per pick task. One unit of cost is one second over; 0 means every tour is within "
        "the limit, or no limit is set."
    )
    description_ko = (
        "트롤리의 순회 시간이 max_seconds를 넘긴 시간(초)입니다. 순회 시간은 경로 길이(주차 위치에서 나가 피킹을 "
        "거쳐 돌아오기까지)를 speed(초당 거리)로 나눈 값에 피킹 작업마다 handling_seconds를 더한 것입니다. 초과한 "
        "1초가 비용 1이며, 0이면 모든 순회가 한도 안에 있거나 한도가 없습니다."
    )
    kinds = {"max_seconds": "amount", "speed": "positive", "handling_seconds": "amount"}
    default_level = "hard"
    max_seconds: float | None = None  # None = no limit
    speed: float = 1.0  # distance units per second
    handling_seconds: float = 0.0  # per pick task
