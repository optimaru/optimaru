from ..._constraint import Constraint


class BedConflictCost(Constraint):
    """Nights in which two stays use the same bed. Default: hard, weight 1000."""

    name = "bed_conflict_cost"
    label_en = "Bed conflict"
    label_ko = "병상 중복 배정"
    description_en = (
        "Nights on which two stays share one bed, summed over every pair of stays in the same bed. "
        "One unit of cost is one shared night; 0 means no bed is double-booked on any night."
    )
    description_ko = (
        "같은 병상에 배정된 두 입원의 기간이 겹치는 밤을 모든 입원 쌍에 대해 더합니다. "
        "비용은 겹치는 밤 1박당 1이며, 0이면 어느 밤에도 한 병상에 두 환자가 배정되지 않습니다."
    )
