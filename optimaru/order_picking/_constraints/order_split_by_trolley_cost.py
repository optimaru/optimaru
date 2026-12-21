from ..._constraint import Constraint


class OrderSplitByTrolleyCost(Constraint):
    """Number of (order, trolley) pairs. Default: soft, weight 1000.

    An order shared by three trolleys costs three times one carried by a single
    trolley. Deliberately expensive relative to the distance terms — orders arriving
    in pieces become a packing problem downstream. Unlike the other constraints the
    raw cost is never 0 while picks are assigned: an order carried whole by one
    trolley still counts 1."""

    name = "order_split_by_trolley_cost"
    label_en = "Order-trolley pairs (order splits)"
    label_ko = "주문-트롤리 쌍(주문 분할)"
    description_en = (
        "The number of (order, trolley) pairs: for each trolley, how many different orders "
        "have a pick on it. An order kept on one trolley counts 1 and one spread over three "
        "trolleys counts 3, so the minimum is the number of orders with assigned picks; "
        "0 only when no pick is assigned."
    )
    description_ko = (
        "(주문, 트롤리) 쌍의 수를 셉니다. 트롤리마다 그 트롤리에 피킹이 하나라도 있는 서로 다른 "
        "주문의 수를 더한 값입니다. 한 트롤리에 모인 주문은 1, 트롤리 세 대에 나뉜 주문은 3이므로 "
        "최솟값은 피킹이 배정된 주문의 수이고, 배정된 피킹이 없을 때만 0입니다."
    )
