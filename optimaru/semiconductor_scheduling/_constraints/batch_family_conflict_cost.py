from ..._constraint import Constraint


class BatchFamilyConflictCost(Constraint):
    """Overlap time of different recipe families on one batch tool. Default: hard, weight 1."""

    name = "batch_family_conflict_cost"
    label_en = "Batch recipe-family conflict"
    label_ko = "배치 레시피 계열 충돌"
    description_en = (
        "On every batch tool, the time two lots of different recipe families run at the same time, summed "
        "over the overlapping pairs. One unit is one time unit of mixed families; 0 means every batch run "
        "holds one family."
    )
    description_ko = (
        "배치 설비마다 레시피 계열이 다른 두 로트가 동시에 처리되는 시간을 겹치는 쌍마다 더합니다. "
        "서로 다른 계열이 함께 처리된 시간 1단위가 비용 1이며, 0이면 모든 배치에 한 계열만 들어갑니다."
    )
