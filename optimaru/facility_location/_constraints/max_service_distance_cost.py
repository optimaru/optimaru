from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxServiceDistanceCost(EnterpriseConstraint):
    """Enterprise: consumers served from too far away. Default: hard, weight 1."""

    name = "max_service_distance_cost"
    label_en = "Service distance"
    label_ko = "서비스 거리"
    description_en = (
        "Distance between a consumer and its facility beyond max_distance, a promise such as next-day delivery "
        "range. One unit of cost is one unit of distance over; 0 means every consumer is within reach."
    )
    description_ko = (
        "고객과 담당 시설 사이의 거리가 max_distance를 넘는 만큼입니다. 익일 배송이 가능한 거리처럼 약속한 범위가 "
        "있을 때 씁니다. 초과 거리 1이 비용 1이며, 0이면 모든 고객이 max_distance 안에 있습니다."
    )
    kinds = {"max_distance": "amount"}
    default_level = "hard"
    max_distance: float | None = None  # None = no limit
