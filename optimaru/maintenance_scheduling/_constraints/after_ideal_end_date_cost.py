from ..._constraint import Constraint


class AfterIdealEndDateCost(Constraint):
    """Calendar days a job ends **after** its ideal end date. Default: soft, weight 10^6.

    A thousand times a tag conflict and a million times early completion — which is why
    this is the soft term the search clears first."""

    name = "after_ideal_end_date_cost"
    label_en = "Finished after the ideal date"
    label_ko = "이상적 종료일보다 늦은 완료"
    description_en = (
        "Calendar days by which an assigned job ends after its ideal end date (ideal_end_date), "
        "summed over the jobs. One unit of cost is one day late; 0 means no job ends late."
    )
    description_ko = (
        "배정된 작업마다 이상적 종료일(ideal_end_date)보다 늦게 끝난 날수를 모두 더합니다. "
        "하루 늦게 끝날 때마다 비용 1이며, 0이면 늦게 끝나는 작업이 없습니다."
    )
