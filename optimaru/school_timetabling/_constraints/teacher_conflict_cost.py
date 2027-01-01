from ..._constraint import Constraint


class TeacherConflictCost(Constraint):
    """Pairs of one teacher's lessons at the same time, team teaching included. Default: hard, weight 1."""

    name = "teacher_conflict_cost"
    label_en = "Teacher double-booking"
    label_ko = "교사 중복 배정"
    description_en = (
        "Pairs of lessons in the same period that share a teacher, counted once per shared teacher "
        "(team teaching included). One unit of cost is one clashing pair; 0 means no teacher stands in two "
        "lessons at once."
    )
    description_ko = (
        "같은 교시에 같은 교사가 맡은 수업 쌍의 수이며, 공동 수업이면 겹친 교사마다 1건으로 계산합니다. "
        "겹친 한 쌍이 비용 1이며, 0이면 어느 교사도 한 교시에 두 수업을 맡지 않습니다."
    )
