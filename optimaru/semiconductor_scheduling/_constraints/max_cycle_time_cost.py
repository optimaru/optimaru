from ..._constraint import Constraint


class MaxCycleTimeCost(Constraint):
    """Lot cycle time beyond its maximum. Default: hard, weight 1."""

    name = "max_cycle_time_cost"
    label_en = "Maximum cycle time"
    label_ko = "최대 사이클 타임"
    description_en = (
        "For every lot with a maximum cycle time and a completed route, the time from release to completion "
        "beyond that maximum. One unit is one time unit over; 0 means every lot completes within its maximum."
    )
    description_ko = (
        "최대 사이클 타임이 있고 공정을 모두 마친 로트마다, 투입부터 완료까지 걸린 시간 중 한도를 넘는 부분을 더합니다. "
        "초과 시간 1단위가 비용 1이며, 0이면 모든 로트가 한도 안에 완료됩니다."
    )
