from ..._constraint import Constraint


class TeacherMaxConsecutivePeriodsCost(Constraint):
    """Periods beyond a teacher's max_consecutive_periods in a row. Default: hard, weight 1."""

    name = "teacher_max_consecutive_periods_cost"
    label_en = "Teacher consecutive periods"
    label_ko = "교사 연속 수업 제한"
    description_en = (
        "Per teacher and day, the periods of each unbroken run beyond max_consecutive_periods. One unit of "
        "cost is one period over the limit; 0 means no teacher teaches longer runs than allowed."
    )
    description_ko = (
        "교사와 요일마다 쉬지 않고 이어진 수업이 max_consecutive_periods를 넘긴 시수입니다. "
        "넘긴 1시간이 비용 1이며, 0이면 어느 교사도 허용보다 길게 연달아 가르치지 않습니다."
    )
