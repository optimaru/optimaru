from ..._constraint import Constraint


class ColorConflictCost(Constraint):
    """Items sharing a bin with another item of the same colour. Default: hard, weight 1.

    Per bin: every item beyond the first of its colour. The exponent shapes each bin's
    sum (red x3 + blue x2 in one bin is 3, so exponent 2 gives 9)."""

    name = "color_conflict_cost"
    label_en = "Color conflict"
    label_ko = "색상 충돌"
    description_en = (
        "Items packed into a bin that already holds an item of the same colour: per bin, every item "
        "beyond the first of its colour counts 1. Items without a colour never count; "
        "0 means no bin holds two items of one colour."
    )
    description_ko = (
        "같은 색 물건이 이미 담긴 상자에 더 담긴 물건의 수입니다. 상자마다 색별로 첫 번째 물건을 뺀 "
        "나머지 물건 하나당 1입니다. 색이 없는 물건은 세지 않으며, 0이면 같은 색 물건 두 개가 "
        "한 상자에 담긴 경우가 없습니다."
    )
