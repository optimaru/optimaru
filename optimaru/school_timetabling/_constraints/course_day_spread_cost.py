from dataclasses import dataclass

from ..._constraint import EnterpriseConstraint


@dataclass(frozen=True)
class CourseDaySpreadCost(EnterpriseConstraint):
    """Enterprise: courses whose lessons crowd into too few days. Default: soft, weight 1."""

    name = "course_day_spread_cost"
    label_en = "Spread over the week"
    label_ko = "요일 분산"
    description_en = (
        "For every course, how many days short its lessons fall of the most they could spread over (one day "
        "per lesson, up to the days of the week), so that a subject is met regularly rather than in a block. "
        "One unit of cost is one missing day; 0 means every course is spread as widely as it can be."
    )
    description_ko = (
        "수업마다 펼칠 수 있는 최대 요일 수(수업 하나에 하루, 주의 요일 수까지)에 몇 날이 모자라는지 셉니다. 과목을 몰아서가 "
        "아니라 고르게 만나게 합니다. 모자란 하루가 비용 1이며, 0이면 모든 수업이 가능한 한 넓게 퍼집니다."
    )
