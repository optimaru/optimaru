from ..._constraint import Constraint


class UsedBinsCost(Constraint):
    """The number of bins in use (the objective). Default: soft, weight 1.

    One total, so the exponent shapes the count itself (count ** exponent).
    """

    name = "used_bins_cost"
    label_en = "Bins used"
    label_ko = "사용한 상자 수"
    description_en = "The number of bins holding at least one item. 0 means no item is packed."
    description_ko = "물품이 하나라도 담긴 상자의 수입니다. 0이면 담긴 물품이 없습니다."
