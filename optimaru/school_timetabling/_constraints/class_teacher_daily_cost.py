from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ClassTeacherDailyCost(EnterpriseConstraint):
    """Enterprise: school days on which a class has no lesson with its homeroom teacher. Default: soft, weight 1."""

    name = "class_teacher_daily_cost"
    label_en = "Homeroom teacher every day"
    label_ko = "담임 매일 수업"
    description_en = (
        "For every listed pair of a class and a teacher (class id, teacher id), the days the class has lessons but none "
        "with that teacher (several pairs of one class: none with any of them). One unit of cost is one such day; 0 means "
        "every listed class meets its homeroom teacher on each of its days."
    )
    description_ko = (
        "pairs에 지정한 학급과 교사의 쌍(학급 id, 교사 id)마다, 학급에 수업은 있는데 그 교사와의 수업이 없는 날의 "
        "수입니다(한 학급에 쌍이 여럿이면 그중 누구와도 없는 날). 그런 하루가 비용 1이며, 0이면 지정한 학급이 수업 "
        "있는 날마다 담임을 만납니다."
    )
    kinds = {"pairs": "label_pairs"}
    pairs: tuple[tuple[str, str], ...] = ()
