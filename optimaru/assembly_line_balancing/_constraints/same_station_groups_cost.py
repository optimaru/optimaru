from ..._constraint import Constraint


class SameStationGroupsCost(Constraint):
    """Same-station groups split over several stations. Default: hard, weight 1."""

    name = "same_station_groups_cost"
    label_en = "Same-station zoning"
    label_ko = "같은 작업장 배치"
    description_en = (
        "For every same-station group, the number of stations its tasks use beyond the first. "
        "0 means each group sits on one station."
    )
    description_ko = (
        "같은 작업장에 모아야 하는 작업 묶음마다, 그 작업들이 쓰는 작업장 수에서 1을 뺀 값을 더합니다. "
        "0이면 모든 묶음이 각각 한 작업장에 모여 있습니다."
    )
