from ..._constraint import Constraint


class TeacherMaxPeriodsCost(Constraint):
    """A teacher's periods beyond the daily and weekly caps. Default: hard, weight 1."""

    name = "teacher_max_periods_cost"
    label_en = "Teacher period limits"
    label_ko = "교사 시수 상한"
    description_en = (
        "Per teacher, the periods beyond max_periods_per_day on each day plus the periods beyond "
        "max_periods_per_week in the week. One unit of cost is one period over a cap; 0 means every teacher "
        "is within both caps."
    )
    description_ko = (
        "교사마다 하루 max_periods_per_day를 넘긴 시수와 주 max_periods_per_week를 넘긴 시수를 더합니다. "
        "상한을 넘은 1시간이 비용 1이며, 0이면 모든 교사가 두 상한을 지킵니다."
    )
