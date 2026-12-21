from ..._constraint import Constraint


class TaskStationBoundsCost(Constraint):
    """Tasks outside their own [min_station, max_station]. Default: hard, weight 1."""

    name = "task_station_bounds_cost"
    label_en = "Task station bounds"
    label_ko = "작업별 작업장 범위"
    description_en = (
        "How many stations each task sits below its min_station or above its max_station, summed. "
        "0 means every task is inside its own station range."
    )
    description_ko = (
        "작업마다 min_station보다 앞쪽으로, 또는 max_station보다 뒤쪽으로 벗어난 작업장 수를 모두 더합니다. "
        "0이면 모든 작업이 자신에게 허용된 작업장 범위 안에 있습니다."
    )
