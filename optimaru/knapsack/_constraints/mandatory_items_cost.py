from ..._constraint import Constraint


class MandatoryItemsCost(Constraint):
    """Mandatory items left out. Default: hard, weight 1."""

    name = "mandatory_items_cost"
    label_en = "Mandatory items"
    label_ko = "필수 물품"
    description_en = (
        "Mandatory items that are not selected; an item listed twice counts twice. "
        "One unit of cost is one missing entry; 0 means every mandatory item is selected."
    )
    description_ko = (
        "선택되지 않은 필수 물품의 수이며, 목록에 두 번 들어 있는 물품은 2개로 계산합니다. "
        "빠진 항목 하나가 비용 1이며, 0이면 필수 물품이 모두 선택되어 있습니다."
    )
