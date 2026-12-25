from ..._constraint import Constraint


class ShippingCost(Constraint):
    """What the parcels cost to ship by billed weight. Default: soft, weight 0 (opt-in).

    A shipment bills its weight, or its box's dimensional weight (ceil(box volume /
    dim_divisor)) when that is more, and pays the price of that weight in the rate table of
    its zone. Its weight says how much volume one unit of money is worth; to minimise the
    shipping cost alone, pick it with `void_volume_cost` and `box_cost` left out."""

    name = "shipping_cost"
    label_en = "Shipping cost"
    label_ko = "운송비"
    description_en = (
        "For each box, over the parcels that ship in it, quantity x the price of a shipment's billed weight "
        "(its weight, or the box's dimensional weight when that is more) in the rate table of its zone. "
        "0 without rate tables; opt-in: at the default weight 0 it scores nothing."
    )
    description_ko = (
        "상자마다 그 상자로 나가는 화물의 수량 x 청구 중량(화물 무게와 상자 부피중량 중 큰 값)에 해당하는 그 구역 "
        "요율표의 운임을 모두 더합니다. 요율표가 없으면 0이며, 기본 가중치 0에서는 점수에 반영되지 않습니다."
    )
