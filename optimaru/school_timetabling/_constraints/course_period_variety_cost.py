from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class CoursePeriodVarietyCost(EnterpriseConstraint):
    """Enterprise: lessons of a course that repeat a period it already uses on another day. Default: soft, weight 1."""

    name = "course_period_variety_cost"
    label_en = "Different periods across days"
    label_ko = "요일마다 다른 교시"
    description_en = (
        "For every course and every period, the days it meets in that period beyond the first (block lessons left out), "
        "so that a subject is not always in the same period. One unit of cost is one repeat; 0 means no course meets in "
        "the same period on two days."
    )
    description_ko = (
        "수업과 교시마다, 그 교시에 수업하는 날이 하루를 넘는 만큼을 더합니다(블록 수업 제외). 한 과목이 늘 같은 "
        "교시에 오지 않게 합니다. 반복 한 번이 비용 1이며, 0이면 어느 수업도 두 날에 같은 교시를 쓰지 않습니다."
    )
