from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class PreferredOrientationCost(EnterpriseConstraint):
    """Enterprise: items placed in another orientation than the preferred one. Default: soft, weight 1."""

    name = "preferred_orientation_cost"
    label_en = "Preferred orientation"
    label_ko = "선호 방향"
    description_en = (
        "Items in items placed rotated from their given orientation, for goods that may be turned but are "
        "better shipped as they are (labels facing out, upright). One unit of cost is one turned item; 0 means "
        "every listed item keeps its orientation."
    )
    description_ko = (
        "items에 지정한 물품 가운데 주어진 방향에서 돌려 실은 물품의 수입니다. 돌려도 되지만 그대로 싣는 편이 나은 "
        "화물에 씁니다(예: 라벨이 바깥을 향하게 싣거나 세워서 싣는 화물). 돌린 물품 하나가 비용 1이며, 0이면 지정한 "
        "물품이 모두 방향을 지킵니다."
    )
    kinds = {"items": "indices"}
    items: tuple[int, ...] = ()  # positions in problem.items; empty = every item
