from ..._constraint import Constraint


class TeacherWorkdayCost(Constraint):
    """(teacher, day) pairs with any lesson. Default: soft, weight 3."""

    name = "teacher_workday_cost"
    label_en = "Teacher workdays"
    label_ko = "교사 출근일"
    description_en = (
        "The days each teacher has at least one lesson, summed over teachers. One unit of cost is one "
        "teacher-day; it pulls each teacher's lessons onto fewer days (0 only without lessons)."
    )
    description_ko = (
        "교사마다 수업이 하나라도 있는 요일 수를 모두 더합니다. 교사의 출근 하루가 비용 1이며, "
        "수업을 더 적은 요일로 모으게 합니다(수업이 없을 때만 0입니다)."
    )
