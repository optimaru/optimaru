from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class CenterOfGravityHeightCost(EnterpriseConstraint):
    """Enterprise: how high the load's centre of gravity sits. Default: soft, weight 1."""

    name = "center_of_gravity_height_cost"
    label_en = "Low centre of gravity"
    label_ko = "낮은 무게중심"
    description_en = (
        "Per used container, the height of the load's centre of gravity above max_height_ratio of the "
        "container's height (0 = count every millimetre), so that heavy items ride low. One unit of cost is "
        "one millimetre; 0 means every load's centre of gravity is low enough."
    )
    description_ko = (
        "사용한 컨테이너마다 적재물의 무게중심 높이가 컨테이너 높이의 max_height_ratio를 넘는 만큼(0이면 전부)을 "
        "밀리미터로 계산합니다. 무거운 물품을 아래에 싣게 합니다. 1밀리미터가 비용 1이며, 0이면 모든 적재물의 "
        "무게중심이 충분히 낮습니다."
    )
    kinds = {"max_height_ratio": "ratio"}
    max_height_ratio: float = 0.0
