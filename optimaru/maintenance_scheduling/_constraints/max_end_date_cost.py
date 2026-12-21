from ..._constraint import Constraint


class MaxEndDateCost(Constraint):
    """Calendar days a job ends after its end deadline. Default: hard, weight 1."""

    name = "max_end_date_cost"
    label_en = "Latest end date"
    label_ko = "종료 기한"
    description_en = (
        "Calendar days by which an assigned job ends after the latest date it may end on "
        "(max_end_date), summed over the jobs. One unit of cost is one day too late; 0 means "
        "every job ends by its latest end date."
    )
    description_ko = (
        "배정된 작업마다 종료일이 종료 기한(max_end_date)을 넘긴 날수를 모두 더합니다. "
        "하루 늦게 끝날 때마다 비용 1이며, 0이면 모든 작업이 종료 기한 안에 끝납니다."
    )
