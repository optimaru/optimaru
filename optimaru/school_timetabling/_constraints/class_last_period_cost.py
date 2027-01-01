from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ClassLastPeriodCost(EnterpriseConstraint):
    """Enterprise: lessons of a class after its last period. Default: hard, weight 1."""

    name = "class_last_period_cost"
    label_en = "Class day length"
    label_ko = "학급 하교 시간"
    description_en = (
        "Lessons of the listed class groups (class ids; empty = every class) placed after last_period, such as "
        "younger grades that finish early. One unit of cost is one such lesson; 0 means every listed class is "
        "done by last_period."
    )
    description_ko = (
        "classes에 지정한 학급(학급 id, 비우면 모든 학급)의 수업 가운데 last_period 교시보다 뒤에 놓인 수업의 "
        "수입니다. 일찍 끝나는 저학년 같은 경우에 씁니다. 그런 수업 하나가 비용 1이며, 0이면 지정한 학급이 모두 "
        "last_period 안에 끝납니다."
    )
    kinds = {"classes": "labels", "last_period": "count"}
    default_level = "hard"
    classes: tuple[str, ...] = ()
    last_period: int = 5
