from ..._constraint import Constraint


class OperatorCleaningConflictCost(Constraint):
    """Overlapping cleaning minutes on lines sharing one operator. Default: hard, weight 1.

    One person cannot clean two machines at once. The conflicting jobs sit on
    **different** lines, so this is a global constraint (two jobs on one line have
    strictly sequential cleaning windows and cannot overlap)."""

    name = "operator_cleaning_conflict_cost"
    label_en = "Operator cleaning overlap"
    label_ko = "작업자 세척 시간 겹침"
    description_en = (
        "Minutes in which the cleaning windows of two jobs overlap on lines run by the same "
        "operator, summed over every such pair of jobs. One unit of cost is one overlapping "
        "minute; 0 means no operator has two cleanings at the same time."
    )
    description_ko = (
        "같은 작업자가 맡은 라인들에서 두 작업의 세척 시간이 겹치는 시간(분)을 그러한 모든 작업 쌍에 대해 "
        "더합니다. 겹치는 1분이 비용 1이며, 0이면 어떤 작업자도 두 세척을 동시에 하지 않습니다."
    )
