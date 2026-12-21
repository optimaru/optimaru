from ..._constraint import Constraint


class VisitGroupCost(Constraint):
    """Grouped visits that are apart from the rest of their group. Default: hard, weight 1000.

    The visits of a `group` are one job: they ride one vehicle together, or all wait.
    A global constraint, since a group spans routes. Engine-only (no CP-SAT plugin)."""

    name = "visit_group_cost"
    label_en = "Visit group"
    label_ko = "방문지 묶음"
    description_en = (
        "Visits that are not where most of their `group` is: on another vehicle, or left unassigned "
        "while the others ride (or riding while the others wait). Each such visit adds 1 to the cost; "
        "0 means every group rides one vehicle together or waits together."
    )
    description_ko = (
        "같은 묶음(`group`)의 방문지 가운데 묶음의 다수와 떨어져 있는 방문지를 셉니다. 다른 차량에 "
        "배정됐거나, 나머지는 배정됐는데 혼자 미배정이거나 그 반대인 방문지 하나가 비용 1이며, 0이면 모든 "
        "묶음이 한 차량에 함께 배정되거나 함께 미배정으로 남습니다."
    )
