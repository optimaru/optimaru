from ..._constraint import Constraint


class MaxStationsCost(Constraint):
    """Tasks placed beyond the line's max_stations. Default: hard, weight 1."""

    name = "max_stations_cost"
    label_en = "Maximum stations"
    label_ko = "최대 작업장 수"
    description_en = (
        "How far each task sits beyond the last station max_stations allows: a task on station s costs "
        "s - max_stations + 1 (stations count from 0). 0 means every task is within the allowed stations."
    )
    description_ko = (
        "작업마다 max_stations가 허용하는 마지막 작업장을 넘어선 만큼을 더합니다. 작업장 번호는 0부터 시작하며, "
        "작업장 s에 놓인 작업의 비용은 s - max_stations + 1입니다. 0이면 모든 작업이 허용된 작업장 안에 있습니다."
    )
