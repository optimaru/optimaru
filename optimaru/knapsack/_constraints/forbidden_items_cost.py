from ..._constraint import Constraint


class ForbiddenItemsCost(Constraint):
    """Forbidden items selected. Default: hard, weight 1."""

    name = "forbidden_items_cost"
    label_en = "Forbidden items"
    label_ko = "금지 물품"
    description_en = (
        "Forbidden items that are selected; an item listed twice counts twice. "
        "One unit of cost is one selected entry; 0 means no forbidden item is selected."
    )
    description_ko = (
        "선택된 금지 물품의 수이며, 목록에 두 번 들어 있는 물품은 2개로 계산합니다. "
        "선택된 항목 하나가 비용 1이며, 0이면 선택된 금지 물품이 없습니다."
    )
