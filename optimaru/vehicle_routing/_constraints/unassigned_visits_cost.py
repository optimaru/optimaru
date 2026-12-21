from ..._constraint import Constraint


class UnassignedVisitsCost(Constraint):
    """Penalty minutes of visits left off every route. Default: medium, weight 1.

    The per-visit penalty defaults to the service time in whole minutes
    (`Visit.unassigned_penalty`); it is penalty minutes, not a count. Unassigned
    visits belong to no unit, so this is a global constraint. The weight is in
    medium units; the domain folds the medium level into the engine soft level
    as `medium * 10^9`."""

    name = "unassigned_visits_cost"
    label_en = "Unassigned visits"
    label_ko = "미배정 방문지"
    description_en = (
        "The unassigned penalty (`unassigned_penalty_minutes`, by default the service time in whole "
        "minutes) of every visit left off all routes, on the medium level. One unit of cost is one "
        "penalty minute; 0 means no visit with a penalty is left out."
    )
    description_ko = (
        "어느 경로에도 들어가지 않은 방문지마다 미배정 페널티(`unassigned_penalty_minutes`, 기본값은 "
        "서비스 시간을 분 단위로 내림한 값)를 미디엄 수준에서 더합니다. 페널티 1분이 비용 1이며, "
        "0이면 페널티가 있는 방문지가 하나도 빠지지 않았습니다."
    )
