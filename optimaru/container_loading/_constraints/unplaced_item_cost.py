from ..._constraint import Constraint


class UnplacedItemCost(Constraint):
    """Required items the decoder could not place. Default: hard, weight 1.

    An item is unplaced when no free corner of its container takes it in an allowed
    orientation: inside the walls, clear of the other items, with enough of its base
    supported. It stays in the loading order and contributes its priority until
    the search finds a placement. Optional items count in `OptionalItemCost`."""

    name = "unplaced_item_cost"
    label_en = "Unplaced required items"
    label_ko = "적재 위치가 없는 필수 물품"
    description_en = (
        "Required items in the loading order that the decoder could not place. Each item needs "
        "a free position in an allowed orientation, without overlap and with enough base support. "
        "Each unplaced required item contributes its priority (1 by default). A cost of 0 means "
        "all required items in the loading order were placed."
    )
    description_ko = (
        "적재 순서에서 배치할 위치를 찾지 못한 필수 물품의 비용입니다. 물품은 허용된 방향으로 놓여야 "
        "하며 다른 물품과 겹치지 않고 바닥 면이 충분히 받쳐져야 합니다. 배치하지 못한 필수 물품의 "
        "priority를 더합니다(기본값 1). 비용이 0이면 적재 순서의 필수 물품을 모두 배치한 것입니다."
    )
