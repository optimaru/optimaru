from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TrolleyWorkloadBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of path length across the used trolleys. Default: soft, weight 1."""

    name = "trolley_workload_balance_cost"
    label_en = "Picker workload balance"
    label_ko = "작업자 업무량 균형"
    description_en = (
        "The gap between the longest and the shortest path of the trolleys that pick anything, so that every "
        "picker walks about as far. One unit of cost is one unit of distance; 0 means every used trolley "
        "travels as far."
    )
    description_ko = (
        "피킹을 맡은 트롤리 가운데 경로가 가장 긴 것과 가장 짧은 것의 차이입니다. 작업자마다 걷는 거리를 비슷하게 합니다. "
        "거리 1이 비용 1이며, 0이면 사용한 트롤리가 모두 같은 거리를 이동합니다."
    )
