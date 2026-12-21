from ..._constraint import Constraint


class SelectionGroupBoundsCost(Constraint):
    """Selection groups below their minimum or above their maximum. Default: hard, weight 1."""

    name = "selection_group_bounds_cost"
    label_en = "Selection group bounds"
    label_ko = "선택 그룹 범위"
    description_en = (
        "How far each selection group's number of selected items falls below its minimum or rises above its "
        "maximum, summed over the groups. One unit of cost is one item too few or too many; "
        "0 means every group is within its bounds."
    )
    description_ko = (
        "선택 그룹마다 선택된 물품 수가 최솟값에 못 미치거나 최댓값을 넘는 만큼을 모두 더합니다. "
        "물품이 하나 모자라거나 남을 때마다 비용 1이며, 0이면 모든 그룹의 선택 수가 범위 안에 있습니다."
    )
