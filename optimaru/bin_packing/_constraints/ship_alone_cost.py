from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ShipAloneCost(EnterpriseConstraint):
    """Enterprise: items that share a bin with an item that must be alone. Default: hard, weight 1."""

    name = "ship_alone_cost"
    label_en = "Ship alone"
    label_ko = "단독 포장"
    description_en = (
        "For every item in items that is in a bin, the other items in that bin, for goods that must have a "
        "bin to themselves. Two listed items in one bin count each other. One unit of cost is one item "
        "sharing a bin with a listed item; 0 means every listed item is alone in its bin."
    )
    description_ko = (
        "items에 지정한 물품이 상자에 담겨 있을 때, 그 상자에 함께 담긴 다른 물품 수입니다. 상자 하나를 혼자 써야 하는 "
        "물품에 씁니다. 지정한 물품 둘이 한 상자에 있으면 양쪽에서 1씩 계산해 2가 됩니다. 지정한 물품과 상자를 함께 "
        "쓰는 물품 하나가 비용 1이며, 0이면 지정한 물품이 모두 혼자 담깁니다."
    )
    kinds = {"items": "indices"}
    default_level = "hard"
    items: tuple[int, ...] = ()  # positions in the items
