from ..._constraint import Constraint


class BoxCost(Constraint):
    """What the boxes shipped cost. Default: soft, weight 1.

    It shares the soft level with the void volume, so its weight says how much
    volume one unit of cost is worth."""

    name = "box_cost"
    label_en = "Box cost"
    label_ko = "상자 비용"
    description_en = (
        "For each box, over the parcels that ship in it, quantity x the box's cost. "
        "0 means the boxes in use cost nothing."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물의 수량 x 상자 단가(cost)를 모두 더합니다. 0이면 사용하는 상자의 단가가 모두 "
        "0입니다."
    )
