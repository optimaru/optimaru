from ..._constraint import Constraint


class ShippingCost(Constraint):
    """What the containers in use cost to ship. Default: soft, weight 0 (opt-in).

    Per container holding a placed item, the price in the rate table of its `zone` of its
    billed weight: the weight of its placed items plus its `tare_weight`, or its dimensional
    weight (ceil(volume / `dim_divisor`)) when that is more. 0 without rate tables. It shares
    the soft level with `UsedContainerCost`, so its weight is what one unit of money is worth
    against one unit of container cost."""

    name = "shipping_cost"
    label_en = "Shipping cost"
    label_ko = "운임"
    description_en = (
        "For each container that holds a placed item, the price of its billed weight in the rate "
        "table of its zone. The billed weight is the weight of its placed items plus its tare, or "
        "its dimensional weight (volume / dim_divisor, rounded up) when that is more. 0 without "
        "rate tables. Off until it is given a weight."
    )
    description_ko = (
        "놓인 물품이 있는 컨테이너마다, 그 구역의 운임표에서 청구 무게에 해당하는 운임을 더합니다. "
        "청구 무게는 놓인 물품의 무게에 tare를 더한 값이고, 부피 무게(부피 / dim_divisor, 올림)가 "
        "더 크면 그 값입니다. 운임표가 없으면 0입니다. 가중치를 주기 전에는 꺼져 있습니다."
    )
