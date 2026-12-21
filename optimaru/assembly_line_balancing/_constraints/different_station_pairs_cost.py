from ..._constraint import Constraint


class DifferentStationPairsCost(Constraint):
    """Different-station pairs sharing a station. Default: hard, weight 1."""

    name = "different_station_pairs_cost"
    label_en = "Different-station zoning"
    label_ko = "다른 작업장 배치"
    description_en = (
        "Pairs of tasks that must be on different stations but share one; each such pair costs 1. "
        "0 means every pair is separated."
    )
    description_ko = (
        "서로 다른 작업장에 있어야 하는 두 작업이 같은 작업장에 놓이면 그 쌍마다 비용 1입니다. "
        "0이면 모든 쌍이 서로 다른 작업장에 있습니다."
    )
