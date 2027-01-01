from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class LoadDistanceCost(EnterpriseConstraint):
    """Enterprise: load carried times distance driven. Default: soft, weight 1."""

    name = "load_distance_cost"
    label_en = "Load-distance"
    label_ko = "적재량 × 거리"
    description_en = (
        "The load on board times the meters driven, summed over every leg of every route, so that heavy drops "
        "come early and little is hauled far. The load follows the route as the capacity cost reads it. One "
        "unit of cost is one unit of load carried one meter; 0 means nothing is carried anywhere."
    )
    description_ko = (
        "모든 경로의 모든 구간에서 실린 짐의 양에 운전한 미터를 곱해 더합니다. 무거운 짐을 먼저 내리고 멀리 싣고 "
        "다니는 짐을 줄이게 합니다. 짐의 양은 차량 용량 제약과 같은 방식으로 계산합니다. 짐 1단위를 1미터 나른 것이 "
        "비용 1이며, 0이면 아무것도 싣고 다니지 않습니다."
    )
