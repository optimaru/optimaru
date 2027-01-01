from ..._constraint import Constraint


class ClassConflictCost(Constraint):
    """Pairs of one class's lessons at the same time. Default: hard, weight 1."""

    name = "class_conflict_cost"
    label_en = "Class double-booking"
    label_ko = "학급 중복 배정"
    description_en = (
        "Pairs of lessons of the same class placed in the same period (a parallel group counts once). "
        "One unit of cost is one clashing pair; 0 means no class has two lessons at once."
    )
    description_ko = (
        "같은 학급의 수업이 같은 교시에 겹친 쌍의 수입니다(분반 묶음은 한 수업으로 계산합니다). "
        "겹친 한 쌍이 비용 1이며, 0이면 어느 학급도 한 교시에 수업이 둘 이상 없습니다."
    )
