from ..._constraint import Constraint


class StackingRuleCost(Constraint):
    """Items standing on each other against a stacking rule, and columns above an item's
    `max_stack_layers`. Default: hard, weight 1.

    An item stands on another when its base rests on the other's top. Each such pair whose
    `stack_group`s a rule of the problem's `stacking_rules` forbids counts 1, and every layer
    a column through an item has beyond its `max_stack_layers` counts 1."""

    name = "stacking_rule_cost"
    label_en = "Stacking rules"
    label_ko = "적층 규칙"
    description_en = (
        "The pairs of items where one stands on the other although a stacking rule forbids "
        "its stack group on the other's, plus, for every item with max_stack_layers, the layers "
        "the tallest column through it has beyond that limit (the item, the items under it down "
        "to the floor and the items on top of it). One unit of cost is one such pair or one "
        "layer too many; 0 means every stacking rule and layer limit holds."
    )
    description_ko = (
        "적층 규칙이 금지한 적층 그룹의 물품 위에 놓인 물품 쌍을 세고, max_stack_layers가 있는 "
        "물품마다 그 물품을 지나는 가장 높은 기둥(그 물품, 그 아래 바닥까지의 물품, 그 위의 "
        "물품)이 한도를 넘는 단 수를 더합니다. 그런 쌍 하나나 넘친 단 하나가 비용 1이며, 0이면 "
        "모든 적층 규칙과 단수 한도가 지켜졌습니다."
    )
