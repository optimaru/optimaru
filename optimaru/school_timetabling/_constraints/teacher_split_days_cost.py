from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TeacherSplitDaysCost(EnterpriseConstraint):
    """Enterprise: free days between a teacher's first and last teaching day of the week. Default: soft, weight 1."""

    name = "teacher_split_days_cost"
    label_en = "Teaching days together"
    label_ko = "교사 출근일 연속"
    description_en = (
        "For each of the listed teachers (teacher ids; empty = every teacher), the days without a lesson between their "
        "first and their last teaching day of the week, so that a part-time teacher's days come in a row. One unit of "
        "cost is one such day; 0 means every listed teacher's teaching days are consecutive."
    )
    description_ko = (
        "teachers에 지정한 교사(교사 id, 비우면 모든 교사)마다, 한 주의 첫 출근일과 마지막 출근일 사이에 수업이 없는 "
        "날의 수입니다. 시간제 교사의 출근일을 붙여 줍니다. 그런 하루가 비용 1이며, 0이면 지정한 교사의 출근일이 모두 "
        "이어져 있습니다."
    )
    kinds = {"teachers": "labels"}
    teachers: tuple[str, ...] = ()
