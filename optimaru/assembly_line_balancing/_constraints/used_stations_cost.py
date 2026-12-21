from ..._constraint import Constraint


class UsedStationsCost(Constraint):
    """The number of stations in use (the SALBP-1 objective). Default: soft, weight 1.

    A step function of "is this station used", so moving one task cannot
    cross it — that is why the domain carries a separate CloseStationMove."""

    name = "used_stations_cost"
    label_en = "Stations used"
    label_ko = "사용 작업장 수"
    description_en = (
        "The number of stations that hold at least one task; each open station costs 1. 0 means no task is assigned."
    )
    description_ko = (
        "작업이 하나 이상 배정된 작업장의 수입니다. 사용하는 작업장 하나가 비용 1이며, 0이면 배정된 작업이 없습니다."
    )
