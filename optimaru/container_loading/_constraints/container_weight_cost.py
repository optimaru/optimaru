from ..._constraint import Constraint


class ContainerWeightCost(Constraint):
    """Weight above a container's `max_weight`. Default: hard, weight 1.

    Counts the whole loading order of the container, in the caller's weight unit. A
    container without `max_weight` costs nothing."""

    name = "container_weight_cost"
    label_en = "Container weight limit"
    label_ko = "컨테이너 중량 한도"
    description_en = (
        "The total weight of the items given to a container above its max_weight, in the "
        "weight unit of the input. One unit of cost is one weight unit over the limit; 0 means "
        "no container is overloaded (a container without max_weight has no limit)."
    )
    description_ko = (
        "컨테이너에 배정된 물품의 총중량이 max_weight를 넘는 만큼을 입력의 중량 단위로 더합니다. "
        "한도를 넘은 중량 1단위가 비용 1이며, 0이면 과적된 컨테이너가 없습니다(max_weight가 "
        "없는 컨테이너는 한도가 없습니다)."
    )
