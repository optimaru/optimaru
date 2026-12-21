from ..._constraint import Constraint


class CourseMaxPeriodsPerDayCost(Constraint):
    """Lessons of a course beyond its daily cap (max_periods_per_day). Default: hard, weight 1."""

    name = "course_max_periods_per_day_cost"
    label_en = "Course periods per day"
    label_ko = "강좌 일일 시수 상한"
    description_en = (
        "Per course and day, the lessons beyond the course's max_periods_per_day. One unit of cost is one "
        "lesson over the cap; 0 means no course exceeds its daily cap."
    )
    description_ko = (
        "강좌와 요일마다 max_periods_per_day를 넘긴 수업 수입니다. 상한을 넘은 수업 1개가 비용 1이며, "
        "0이면 어느 강좌도 하루 상한을 넘지 않습니다."
    )
