from ..._constraint import Constraint


class SingleContainerCost(Constraint):
    """Groups that must ship in one container but are in several. Default: hard, weight 1.

    For each group with `single_container` in `group_rules`: the containers with a placed item of it beyond the
    first. One total over all groups.
    """

    name = "single_container_cost"
    label_en = "Groups in one container"
    label_ko = "한 컨테이너에 실을 그룹"
    description_en = (
        "For each group whose rule asks for one container, the number of containers that hold a "
        "placed item of the group, beyond the first. Items left out do not count. 0 means every "
        "such group stands in one container."
    )
    description_ko = (
        "한 컨테이너(single_container) 규칙이 있는 그룹마다, 그 그룹의 물품이 놓인 컨테이너 수에서 "
        "1을 뺀 값을 더합니다. 싣지 못한 물품은 제외합니다. 0이면 그런 그룹이 모두 한 컨테이너에 "
        "있습니다."
    )
