from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class CourseSamePeriodCost(EnterpriseConstraint):
    """Enterprise: lessons of a course away from the period it uses most. Default: soft, weight 1."""

    name = "course_same_period_cost"
    label_en = "Same period every day"
    label_ko = "매일 같은 교시"
    description_en = (
        "For every course, the lessons (block lessons left out) that are not in the period the course uses most often "
        "across the week. One unit of cost is one such lesson; 0 means every course always meets in the same period."
    )
    description_ko = (
        "수업마다, 그 수업이 한 주에 가장 자주 쓰는 교시가 아닌 교시에 놓인 수업의 수입니다(블록 수업 제외). 그런 "
        "수업 하나가 비용 1이며, 0이면 모든 수업이 늘 같은 교시에 있습니다."
    )
