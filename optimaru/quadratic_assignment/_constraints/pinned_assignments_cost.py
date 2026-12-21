from ..._constraint import Constraint


class PinnedAssignmentsCost(Constraint):
    """Fixed locations that do not hold their facility. Default: hard, weight 1."""

    name = "pinned_assignments_cost"
    label_en = "Pinned assignments"
    label_ko = "고정 배치"
    description_en = (
        "Locations listed in fixed_assignments that do not hold their facility (an empty location counts too); "
        "two locations pinned to the same facility cost at least 1. One unit of cost is one pin not kept; "
        "0 means every fixed location holds its facility."
    )
    description_ko = (
        "fixed_assignments에 지정된 위치 가운데 해당 시설이 놓이지 않은 위치의 수이며, 비어 있는 위치도 포함합니다. "
        "같은 시설을 두 위치에 고정하면 비용은 최소 1입니다. 지켜지지 않은 고정 배치 하나가 비용 1이며, "
        "0이면 모든 고정 위치에 해당 시설이 놓여 있습니다."
    )
