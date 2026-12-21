from ..._constraint import Constraint


class IncompleteGroupCost(Constraint):
    """Groups loaded in part although their rule asks for all or none. Default: hard, weight 1.

    For each group whose `group_rules` entry sets `all_or_none`, the smaller of its placed
    items and the items left out: what it takes to load it whole or not at all. Use it on
    groups of `optional` items: a group of required items is already all through
    `UnplacedItemCost`, and taking one more of them out trades one cost for the other. A global
    constraint: a single total."""

    name = "incomplete_group_cost"
    label_en = "Groups loaded in part"
    label_ko = "일부만 실린 그룹"
    description_en = (
        "For each group whose rule asks for all or none, the smaller of the number of its items "
        "that are placed and the number that are left out. A group of five with three placed "
        "costs 2; 0 means every such group is loaded whole or not at all."
    )
    description_ko = (
        "전량 아니면 제외(all_or_none) 규칙이 있는 그룹마다, 실린 물품 수와 빠진 물품 수 중 "
        "작은 값을 더합니다. 다섯 개 중 세 개가 실린 그룹은 2입니다. 0이면 그런 그룹이 모두 "
        "전부 실렸거나 하나도 실리지 않았습니다."
    )
