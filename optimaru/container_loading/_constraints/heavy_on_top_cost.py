from dataclasses import dataclass

from ..._constraint import EnterpriseConstraint


@dataclass(frozen=True)
class HeavyOnTopCost(EnterpriseConstraint):
    """Enterprise: items resting on a lighter item. Default: soft, weight 1."""

    name = "heavy_on_top_cost"
    label_en = "Heavy items below"
    label_ko = "무거운 물품 아래"
    description_en = (
        "Weight by which an item outweighs the lightest item it rests on, for loads that should go heaviest "
        "first even where the stacking limits allow otherwise. One unit of cost is one unit of weight; 0 means "
        "no item rests on a lighter one."
    )
    description_ko = (
        "물품이 받치고 있는 가장 가벼운 물품보다 무거운 만큼의 무게입니다. 적재 한도가 허락해도 무거운 것부터 싣게 합니다. "
        "무게 1이 비용 1이며, 0이면 어떤 물품도 더 가벼운 물품 위에 있지 않습니다."
    )
