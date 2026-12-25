from ..._constraint import Constraint


class ItemConflictCost(Constraint):
    """Conflict pairs placed in one bin. Default: hard, weight 1.

    Per bin: the listed pairs with both items in it (a pair listed twice counts twice).
    The exponent shapes each bin's count."""

    name = "item_conflict_cost"
    label_en = "Item conflicts"
    label_ko = "물건 충돌"
    description_en = (
        "Conflict pairs whose two items share a bin, one per listed pair. "
        "0 means every conflicting pair is packed apart."
    )
    description_ko = (
        "함께 담으면 안 되는 물건 쌍 가운데 두 물건이 같은 상자에 담긴 쌍의 수입니다. 목록에 지정된 쌍 하나당 1이며, "
        "0이면 모든 충돌 쌍이 서로 다른 상자에 담겨 있습니다."
    )
