from ..._constraint import Constraint


class ForbiddenTaskStationsCost(Constraint):
    """Tasks on one of their forbidden_stations. Default: hard, weight 1."""

    name = "forbidden_task_stations_cost"
    label_en = "Forbidden task stations"
    label_ko = "금지 작업장"
    description_en = (
        "Tasks assigned to a station listed in their forbidden_stations; each costs 1. "
        "0 means no task is on a forbidden station."
    )
    description_ko = (
        "작업이 자신의 forbidden_stations에 포함된 작업장에 배정되면 그 작업마다 비용 1입니다. "
        "0이면 금지된 작업장에 놓인 작업이 없습니다."
    )
