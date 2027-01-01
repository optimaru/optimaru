from ..._constraint import Constraint


class PinnedAssignmentsCost(Constraint):
    """Frozen operations that moved off their pinned machine or time. Default: hard, weight 1."""

    name = "pinned_assignments_cost"
    label_en = "Pinned assignments"
    label_ko = "고정 배정"
    description_en = (
        "Counts the pinned assignments whose operation is missing or runs on another machine, start or end. "
        "One unit is one moved pin; 0 means every pin is kept."
    )
    description_ko = (
        "공정이 배정되지 않았거나 설비, 시작 시각, 종료 시각 중 하나라도 달라진 고정 배정의 수입니다. "
        "어긋난 고정 배정 하나가 비용 1이며, 0이면 모든 고정 배정이 지켜집니다."
    )
