from ..._constraint import Constraint


class BeforeIdealEndDateCost(Constraint):
    """Calendar days a job ends **before** its ideal end date. Default: soft, weight 1.

    The cheapest of the three soft terms by design — bringing maintenance forward
    throws away remaining service life, but that loss is light."""

    name = "before_ideal_end_date_cost"
    label_en = "Finished before the ideal date"
    label_ko = "이상적 종료일보다 이른 완료"
    description_en = (
        "Calendar days by which an assigned job ends before its ideal end date (ideal_end_date), "
        "summed over the jobs. One unit of cost is one day early; 0 means no job ends early."
    )
    description_ko = (
        "배정된 작업마다 이상적 종료일(ideal_end_date)보다 일찍 끝난 날수를 모두 더합니다. "
        "하루 일찍 끝날 때마다 비용 1이며, 0이면 일찍 끝나는 작업이 없습니다."
    )
