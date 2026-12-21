from ..._constraint import Constraint


class GroupSplitCost(Constraint):
    """Groups spread over several containers. Default: soft, weight 1.

    Items with the same `group` (the items of an order) belong in one container. A global
    constraint: a single total, not a cost per container."""

    name = "group_split_cost"
    label_en = "Split groups"
    label_ko = "나뉜 그룹"
    description_en = (
        "For each group, the number of containers that hold one of its items beyond the first. "
        "A group kept in one container costs 0, one spread over three containers costs 2. "
        "0 means every group is together (or no item has a group)."
    )
    description_ko = (
        "그룹마다 그 그룹의 물품이 들어 있는 컨테이너 수에서 1을 뺀 값을 더합니다. 한 컨테이너에 "
        "모인 그룹은 0, 컨테이너 세 개에 나뉜 그룹은 2입니다. 0이면 모든 그룹이 한곳에 모여 "
        "있습니다(또는 그룹이 지정된 물품이 없습니다)."
    )
