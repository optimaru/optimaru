from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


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
        "수업마다, 나눠 배치할 수 있는 최대 요일 수(수업 하나에 하루, 주의 요일 수까지)에 모자라는 일수를 더합니다. "
        "한 과목이 며칠에 몰리지 않고 한 주에 고르게 놓이게 합니다. 모자란 하루가 비용 1이며, 0이면 모든 수업이 "
        "가능한 한 여러 요일에 나뉘어 있습니다."
    )
