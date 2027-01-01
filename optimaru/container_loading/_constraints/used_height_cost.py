from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class UsedHeightCost(EnterpriseConstraint):
    """Enterprise: how high each load reaches. Default: soft, weight 1."""

    name = "used_height_cost"
    label_en = "Low loads"
    label_ko = "낮은 적재"
    description_en = (
        "Per used container, the highest point of the load: the largest top (z plus placed height) of its "
        "placed items, so that loads stay low and stable. One unit of cost is one millimetre; 0 only for an "
        "empty container."
    )
    description_ko = (
        "사용한 컨테이너마다 적재물의 가장 높은 지점, 즉 놓인 물품의 윗면(z + 놓인 높이) 가운데 가장 높은 값입니다. "
        "적재물을 낮고 안정되게 싣게 합니다. 1밀리미터가 비용 1이며, 빈 컨테이너만 0입니다."
    )
