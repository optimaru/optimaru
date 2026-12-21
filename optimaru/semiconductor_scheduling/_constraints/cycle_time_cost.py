from ..._constraint import Constraint


class CycleTimeCost(Constraint):
    """Elapsed time from lot release to completion. Default: soft, weight 1."""

    name = "cycle_time_cost"
    label_en = "Total cycle time"
    label_ko = "총 사이클 타임"
    description_en = (
        "For every lot with a completed route, the time from its release to its completion, summed. One "
        "unit is one time unit; 0 means no lot has completed its route."
    )
    description_ko = (
        "공정을 모두 마친 로트마다 투입부터 완료까지 걸린 시간을 더합니다. "
        "시간 1단위가 비용 1이며, 0이면 공정을 마친 로트가 없습니다."
    )
