from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class CourseMinDaysBetweenCost(EnterpriseConstraint):
    """Enterprise: two teaching days of a course fewer than `min_days` apart. Default: soft, weight 1."""

    name = "course_min_days_between_cost"
    label_en = "Days between a course's lessons"
    label_ko = "수업 간 최소 간격"
    description_en = (
        "For every course, the pairs of days with a lesson that are fewer than min_days apart (2 = not on consecutive "
        "days); with wrap, the last and the first day of the week count as neighbours. One unit of cost is one such pair "
        "of days; 0 means every course's days are at least min_days apart."
    )
    description_ko = (
        "수업(과목 배정)마다, 수업이 있는 두 날의 간격이 min_days보다 가까운 쌍의 수입니다(2면 이틀 연속 "
        "금지). wrap이면 주의 마지막 날과 첫날도 이웃으로 봅니다. 그런 날짜 쌍 하나가 비용 1이며, 0이면 모든 "
        "수업의 요일이 min_days 이상 떨어져 있습니다."
    )
    kinds = {"min_days": "count", "wrap": "flag"}
    min_days: int = 2
    wrap: bool = False
