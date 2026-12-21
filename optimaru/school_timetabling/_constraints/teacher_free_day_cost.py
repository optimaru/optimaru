from ..._constraint import Constraint


class TeacherFreeDayCost(Constraint):
    """Worked requested free days: teacher-days with lessons on a preferred free day. Default: soft, weight 30."""

    name = "teacher_free_day_cost"
    label_en = "Worked requested free days"
    label_ko = "희망 공강일 출근"
    description_en = (
        "Days a teacher asked to keep free (preferred_free_days) on which they still have a lesson. "
        "One unit of cost is one worked requested free day; 0 means every requested free day stays free."
    )
    description_ko = (
        "교사가 비워 두기를 희망한 요일(preferred_free_days)에 수업이 잡힌 날 수입니다. "
        "희망 공강일에 출근하는 하루가 비용 1이며, 0이면 희망 공강일이 모두 비어 있습니다."
    )
