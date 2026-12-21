from ..._constraint import Constraint


class StackingLoadCost(Constraint):
    """Weight resting on an item above its `max_load_on_top`. Default: hard, weight 1.

    Every item passes its own weight and what rests on it down to the items right under
    it, shared by contact area. `max_load_on_top=0` means nothing may stand on the item."""

    name = "stacking_load_cost"
    label_en = "Stacking load limit"
    label_ko = "적층 하중 한도"
    description_en = (
        "The weight resting on an item above its max_load_on_top. An item passes its own "
        "weight and the load on it down to the items directly under it, in proportion to the "
        "contact area. One unit of cost is one weight unit over an item's limit (rounded up per "
        "item); 0 means no item carries more than it can."
    )
    description_ko = (
        "물품 위에 실린 하중이 그 물품의 max_load_on_top을 넘는 만큼을 더합니다. 각 물품은 자기 "
        "무게와 위에 실린 하중을 바로 아래 물품들에 접촉 면적에 비례해 전달합니다. 한도를 넘은 "
        "중량 1단위가 비용 1이며(물품별 올림), 0이면 어떤 물품도 견딜 수 있는 것보다 많이 "
        "받치고 있지 않습니다."
    )
