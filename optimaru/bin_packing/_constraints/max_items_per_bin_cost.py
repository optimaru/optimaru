from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxItemsPerBinCost(EnterpriseConstraint):
    """Enterprise: items in one bin beyond `value`. Default: hard, weight 1."""

    name = "max_items_per_bin_cost"
    label_en = "Items per bin"
    label_ko = "상자당 물품 수"
    description_en = (
        "Items a bin holds beyond value, such as slots or handling limits. One unit of cost is one item too "
        "many; 0 means no bin holds more than value items."
    )
    description_ko = (
        "상자에 value를 넘겨 담긴 물품 수입니다. 칸 수나 취급 한도에 씁니다. 초과한 물품 하나가 비용 1이며, 0이면 어느 "
        "상자도 value개보다 많이 담지 않습니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 10
