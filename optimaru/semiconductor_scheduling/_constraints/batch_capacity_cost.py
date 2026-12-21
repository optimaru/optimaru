from ..._constraint import Constraint


class BatchCapacityCost(Constraint):
    """Capacity-time above a batch tool's simultaneous lot limit. Default: hard, weight 1."""

    name = "batch_capacity_cost"
    label_en = "Batch capacity"
    label_ko = "배치 용량"
    description_en = (
        "On every batch tool, the time during which it runs more lots than its batch capacity, weighted "
        "by the excess. One unit is one lot-time unit above capacity; 0 means no batch tool is overfilled."
    )
    description_ko = (
        "배치 설비마다 배치 용량보다 많은 로트를 처리하는 시간에 초과 로트 수를 곱해 더합니다. "
        "로트 하나가 시간 1단위만큼 용량을 넘으면 비용 1이며, 0이면 용량을 넘긴 배치 설비가 없습니다."
    )
