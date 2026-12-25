from ..._constraint import Constraint


class DayCrossingCost(Constraint):
    """Meetings whose last grain falls on a different day than the first. Default: hard, weight 1.

    Counted per TimeGrain at the last index on another day. Running off the calendar entirely gives 0 — `overtime_cost`
    values that."""

    name = "day_crossing_cost"
    label_en = "Day crossing"
    label_ko = "날짜를 넘기는 회의"
    description_en = (
        "Meetings whose last time grain falls on a different day than their first. One unit of cost is one "
        "time grain at the meeting's last grain index on another day (normally one per crossing meeting); "
        "0 means every meeting starts and ends on the same day. A meeting that runs off the calendar costs 0 "
        "here; `overtime_cost` prices it."
    )
    description_ko = (
        "시작한 날과 다른 날에 마지막 시간 그레인이 놓이는 회의를 셉니다. 회의의 마지막 그레인 인덱스에 있는 시간 "
        "그레인 가운데 시작일과 다른 날의 그레인 하나가 비용 1이며(보통 날을 넘는 회의 하나당 1), 0이면 모든 회의가 "
        "같은 날 시작하고 끝납니다. 달력 밖으로 넘어가는 회의는 여기서 비용이 0이며, 그 비용은 `overtime_cost`가 "
        "계산합니다."
    )
