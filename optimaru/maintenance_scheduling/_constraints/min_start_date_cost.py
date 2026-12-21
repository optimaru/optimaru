from ..._constraint import Constraint


class MinStartDateCost(Constraint):
    """Calendar days a job starts before its earliest start date. Default: hard, weight 1."""

    name = "min_start_date_cost"
    label_en = "Earliest start date"
    label_ko = "시작 가능일"
    description_en = (
        "Calendar days by which an assigned job starts before its earliest allowed start date "
        "(min_start_date), summed over the jobs. One unit of cost is one day too early; 0 means "
        "every job starts on or after its earliest start date."
    )
    description_ko = (
        "배정된 작업마다 시작일이 시작 가능일(min_start_date)보다 앞선 날수를 모두 더합니다. "
        "하루 일찍 시작할 때마다 비용 1이며, 0이면 모든 작업이 시작 가능일 당일이나 그 뒤에 시작합니다."
    )
