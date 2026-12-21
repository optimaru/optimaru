from ..._constraint import Constraint


class FixedTaskStationsCost(Constraint):
    """Tasks not on their fixed_station. Default: hard, weight 1."""

    name = "fixed_task_stations_cost"
    label_en = "Fixed task stations"
    label_ko = "고정 작업장"
    description_en = (
        "Tasks with a fixed_station that are assigned to another station; each costs 1. "
        "0 means every fixed task is on its station."
    )
    description_ko = (
        "fixed_station이 지정된 작업이 다른 작업장에 배정되면 그 작업마다 비용 1입니다. "
        "0이면 고정된 작업이 모두 지정된 작업장에 있습니다."
    )
