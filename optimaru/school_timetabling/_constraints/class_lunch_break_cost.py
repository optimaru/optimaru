from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ClassLunchBreakCost(EnterpriseConstraint):
    """Enterprise: school days of a class without a free period in the lunch window. Default: hard, weight 1."""

    name = "class_lunch_break_cost"
    label_en = "Class lunch break"
    label_ko = "학급 점심 시간 보장"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class) and each day it has a lesson, 1 when fewer "
        "than min_free of the periods first_period to last_period are free of lessons. One unit of cost is one day "
        "without a lunch break; 0 means every listed class has min_free free periods in the window on each of its days."
    )
    description_ko = (
        "classes에 지정한 학급(학급 id, 비우면 모든 학급)마다, 수업이 있는 날에 first_period 교시부터 last_period "
        "교시까지 중 수업 없는 교시가 min_free보다 적으면 1입니다. 점심 시간이 없는 하루가 비용 1이며, 0이면 지정한 "
        "학급이 수업 있는 날마다 그 시간대에 min_free 교시 이상 비어 있습니다."
    )
    kinds = {"classes": "labels", "first_period": "count", "last_period": "count", "min_free": "count"}
    default_level = "hard"
    ordered = (("first_period", "last_period"),)
    classes: tuple[str, ...] = ()
    first_period: int = 4
    last_period: int = 5
    min_free: int = 1
