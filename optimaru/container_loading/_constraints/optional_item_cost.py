from ..._constraint import Constraint


class OptionalItemCost(Constraint):
    """Optional items left out. Default: soft, weight 1.

    An item with `optional=True` is loaded where there is room; left out, it counts its
    `priority` here (and nothing in `UnplacedItemCost`)."""

    name = "optional_item_cost"
    label_en = "Optional items left out"
    label_ko = "싣지 못한 선택 물품"
    description_en = (
        "For each container, the priorities of the optional items of its loading order that "
        "found no place (1 each by default). One unit of cost is one optional item of priority 1 "
        "left out; 0 means every optional item is loaded (or there is none)."
    )
    description_ko = (
        "컨테이너마다 적재 순서에 있지만 적재 위치를 찾지 못한 선택 물품(optional)의 priority를 "
        "더합니다(기본 1). priority 1인 선택 물품 하나가 빠지면 비용 1이며, 0이면 모든 선택 "
        "물품이 실렸습니다(또는 선택 물품이 없습니다)."
    )
