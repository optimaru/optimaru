from ..._constraint import Constraint


class UnloadingOrderCost(Constraint):
    """Items in the way of one that leaves earlier. Default: hard, weight 1.

    A lower `unload_order` leaves first (a route's stop number). An item blocks another
    when it stands between it and the door, or above it. With the problem's
    `unloading_policy="reach"`, an item that lies wholly within `reach_length` of the other's
    door-side face is not in its way; an item with `manual_unload` on top of the other is not
    either. Items without `unload_order` are not counted."""

    name = "unloading_order_cost"
    label_en = "Unloading order"
    label_ko = "하차 순서"
    description_en = (
        "The pairs of items in one container where an item that is unloaded later blocks one "
        "that is unloaded earlier: it stands between that item and the door, or on top of it. "
        "One unit of cost is one such pair; 0 means every item can be taken out towards the door "
        "when its stop comes. Under the reach policy an item within reach_length of the other's "
        "door-side face does not count, and an item with manual_unload on top of another does "
        "not count. Items without unload_order are ignored."
    )
    description_ko = (
        "한 컨테이너 안에서 나중에 내릴 물품이 먼저 내릴 물품을 막고 있는 쌍을 셉니다. 그 물품과 "
        "문 사이에 있거나 그 위에 놓인 경우입니다. 한 쌍이 비용 1이며, 0이면 모든 물품을 자기 "
        "하차 순서에 문 쪽으로 꺼낼 수 있습니다. reach 정책에서는 상대 물품의 문 쪽 면에서 "
        "reach_length 안에 들어온 물품을 세지 않고, manual_unload 물품이 위에 놓인 경우도 세지 "
        "않습니다. unload_order가 없는 물품은 세지 않습니다."
    )
