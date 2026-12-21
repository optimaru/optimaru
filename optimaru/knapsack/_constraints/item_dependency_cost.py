from ..._constraint import Constraint


class ItemDependencyCost(Constraint):
    """Selected items whose required item is left out. Default: hard, weight 1."""

    name = "item_dependency_cost"
    label_en = "Item dependency"
    label_ko = "물품 의존 관계"
    description_en = (
        "Selected items whose required item is not selected, counted per (item, required item) pair. "
        "One unit of cost is one unmet requirement; 0 means every selected item has what it requires."
    )
    description_ko = (
        "선택된 물품이 필요로 하는 물품이 선택되지 않은 경우를 (물품, 필요 물품) 쌍마다 셉니다. "
        "충족되지 않은 쌍 하나가 비용 1이며, 0이면 선택된 모든 물품의 필요 물품이 함께 선택되어 있습니다."
    )
