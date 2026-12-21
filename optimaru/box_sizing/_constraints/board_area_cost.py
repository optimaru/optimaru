from ..._constraint import Constraint


class BoardAreaCost(Constraint):
    """The board the boxes shipped are made of. Default: soft, weight 0 (opt-in).

    Pick it with a weight to prefer the boxes that use less board: its weight says how much
    volume one unit of area is worth, as it shares the soft level with the void volume."""

    name = "board_area_cost"
    label_en = "Board area"
    label_ko = "골판지 면적"
    description_en = (
        "For each box, over the parcels that ship in it, quantity x 2 (lw + lh + wh): the board of the boxes "
        "shipped. Opt-in: at the default weight 0 it scores nothing."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물의 수량 x 2(lw + lh + wh)를 모두 더합니다. 배송되는 상자의 골판지 "
        "면적이며, 기본 가중치 0에서는 점수에 반영되지 않습니다."
    )
