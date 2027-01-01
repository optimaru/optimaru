from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxDistinctClassesPerBinCost(EnterpriseConstraint):
    """Enterprise: too many different classes of item in one bin. Default: hard, weight 1."""

    name = "max_distinct_classes_per_bin_cost"
    label_en = "Classes per bin"
    label_ko = "상자당 품목 종류 수"
    description_en = (
        "Distinct classes among a bin's items beyond value. classes gives each item one class label, such as "
        "its product, its order or its department; an item without a class is never counted. One unit of cost "
        "is one class too many in one bin; 0 means no bin holds more than value classes."
    )
    description_ko = (
        "상자에 담긴 물품들의 서로 다른 분류 수가 value를 넘긴 만큼입니다. classes에 물품마다 분류 라벨 하나(품목, "
        "주문, 부서 등)를 지정하며, 분류가 없는 물품은 제외합니다. 한 상자에서 초과한 분류 하나가 비용 1이며, "
        "0이면 어느 상자도 value가지보다 많은 분류를 담지 않습니다."
    )
    kinds = {"classes": "index_labels", "value": "count"}
    default_level = "hard"
    classes: tuple[tuple[int, str], ...] = ()  # (item, class)
    value: int = 1
