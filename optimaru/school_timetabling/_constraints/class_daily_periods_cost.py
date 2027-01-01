from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ClassDailyPeriodsCost(EnterpriseConstraint):
    """Enterprise: a class's periods on a day outside [min_per_day, max_per_day]. Default: soft, weight 1."""

    name = "class_daily_periods_cost"
    label_en = "Class periods per day"
    label_ko = "학급 일일 교시 수"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class) and each day it has a lesson, the periods "
        "with a lesson above max_per_day (None = no cap) plus the periods short of min_per_day. One unit of cost is one "
        "period; 0 means every listed class has between min_per_day and max_per_day periods on each of its days."
    )
    description_ko = (
        "classes에 지정한 학급(학급 id, 비우면 모든 학급)마다, 수업이 있는 날의 수업 교시 수가 max_per_day(None이면 "
        "상한 없음)를 넘는 만큼과 min_per_day에 모자라는 만큼을 더합니다. 한 교시가 비용 1이며, 0이면 지정한 학급이 "
        "수업 있는 날마다 min_per_day 이상 max_per_day 이하로 수업합니다."
    )
    kinds = {"classes": "labels", "min_per_day": "whole", "max_per_day": "count"}
    ordered = (("min_per_day", "max_per_day"),)
    classes: tuple[str, ...] = ()
    min_per_day: int = 0
    max_per_day: int | None = 6
