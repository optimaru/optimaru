from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class GroupMixingCost(EnterpriseConstraint):
    """Enterprise: more groups in one container than `max_distinct`. Default: hard, weight 1."""

    name = "group_mixing_cost"
    label_en = "Groups per container"
    label_ko = "컨테이너당 그룹 수"
    description_en = (
        "Per container, the distinct groups (an item's group) among its placed items beyond max_distinct "
        "(default 1: consignments are not mixed). Items without a group are not counted. One unit of cost is "
        "one group too many; 0 means no container mixes more than max_distinct groups."
    )
    description_ko = (
        "컨테이너마다 놓인 물품들의 서로 다른 그룹(물품의 group) 수가 max_distinct(기본 1: 화물을 섞지 않음)를 넘는 "
        "만큼입니다. 그룹이 없는 물품은 제외합니다. 초과한 그룹 하나가 비용 1이며, 0이면 어떤 컨테이너도 "
        "max_distinct보다 많은 그룹을 섞지 않습니다."
    )
    kinds = {"max_distinct": "count"}
    default_level = "hard"
    max_distinct: int = 1
