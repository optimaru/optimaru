from ..._constraint import Constraint


class TeacherGapCost(Constraint):
    """Idle periods inside a teacher's day. Default: soft, weight 20."""

    name = "teacher_gap_cost"
    label_en = "Teacher gaps"
    label_ko = "교사 공강"
    description_en = (
        "Free periods between a teacher's first and last lesson of a day, summed over teachers and days. "
        "One unit of cost is one idle period; 0 means every teacher's day is one compact run."
    )
    description_ko = (
        "교사의 하루 첫 수업과 마지막 수업 사이에 빈 교시 수를 교사와 요일에 걸쳐 더합니다. "
        "빈 교시 1개가 비용 1이며, 0이면 모든 교사의 하루가 빈틈없이 이어집니다."
    )
