from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ResourceLevelingCost(EnterpriseConstraint):
    """Enterprise: the ups and downs of renewable resource use over time. Default: soft, weight 1."""

    name = "resource_leveling_cost"
    label_en = "Resource leveling"
    label_ko = "자원 평준화"
    description_en = (
        "Per renewable resource, the sum over time of the change in units used from one period to the next, "
        "so that crews and machines are used steadily rather than in peaks. One unit of cost is one unit of "
        "change; 0 means every resource is used at a constant level."
    )
    description_ko = (
        "재생 자원마다 한 기간에서 다음 기간으로 넘어갈 때 사용량이 바뀐 크기를 모두 더합니다. 인력과 장비를 "
        "들쭉날쭉하지 않고 고르게 쓰게 합니다. 변화량 1이 비용 1이며, 0이면 모든 자원이 일정하게 쓰입니다."
    )
