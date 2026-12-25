from dataclasses import dataclass

from ..._constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MixedSupportCost(EnterpriseConstraint):
    """Enterprise: items resting on more than one item. Default: soft, weight 1."""

    name = "mixed_support_cost"
    label_en = "Single support"
    label_ko = "단일 받침"
    description_en = (
        "Placed items above the floor that rest on more than one item (their base meets the tops of two or "
        "more items with a positive area), for column stacking: a stack that stands on one item does not "
        "shift when its neighbours settle. One unit of cost is one such item; 0 means every stacked item "
        "stands on a single item."
    )
    description_ko = (
        "바닥 위에 놓인 물품 가운데 둘 이상의 물품에 걸쳐 얹힌 것(밑면이 두 개 이상의 물품 윗면과 0보다 큰 면적으로 "
        "닿는 것)을 셉니다. 물품을 기둥 모양으로 쌓을 때 씁니다. 물품 하나 위에 쌓은 짐은 옆 짐이 내려앉아도 "
        "흔들리지 않습니다. 그런 물품 하나가 비용 1이며, 0이면 쌓인 물품이 모두 물품 하나 위에만 놓여 있습니다."
    )
