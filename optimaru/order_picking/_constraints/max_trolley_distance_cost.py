from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxTrolleyDistanceCost(EnterpriseConstraint):
    """Enterprise: path length beyond a limit per trolley. Default: hard, weight 1."""

    name = "max_trolley_distance_cost"
    label_en = "Maximum pick path"
    label_ko = "최대 피킹 경로"
    description_en = (
        "Distance a trolley's path runs beyond max_distance, the most one picker should walk in one tour. "
        "One unit of cost is one unit of distance over; 0 means every path is within the limit."
    )
    description_ko = (
        "트롤리 경로가 max_distance(작업자 한 명이 한 번에 걸을 최대 거리)를 넘긴 거리입니다. 초과 거리 1이 비용 1이며, "
        "0이면 모든 경로가 한도 안에 있습니다."
    )
    kinds = {"max_distance": "amount"}
    default_level = "hard"
    max_distance: float | None = None  # None = no limit
