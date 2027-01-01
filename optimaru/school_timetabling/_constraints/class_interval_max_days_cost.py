from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ClassIntervalMaxDaysCost(EnterpriseConstraint):
    """Enterprise: days a class has lessons inside a period range, beyond `max_days`. Default: hard, weight 1."""

    name = "class_interval_max_days_cost"
    label_en = "Class days in a period range"
    label_ko = "학급 특정 교시대 일수"
    description_en = (
        "For each of the listed class groups (class ids; empty = every class), the days with a lesson in the periods "
        "first_period to last_period (None = the end of the day) beyond max_days, such as a seventh period on one day "
        "only. One unit of cost is one day too many; 0 means every listed class has lessons in that range on at most "
        "max_days days."
    )
    description_ko = (
        "classes에 지정한 학급(학급 id, 비우면 모든 학급)마다, first_period 교시부터 last_period 교시(None이면 하루 "
        "끝)까지에 수업이 있는 날이 max_days를 넘는 일수입니다. '7교시는 주 1일만' 같은 조건입니다. 넘은 하루가 비용 "
        "1이며, 0이면 지정한 학급이 그 교시대에 max_days일 이하로 수업합니다."
    )
    kinds = {"classes": "labels", "first_period": "count", "last_period": "count", "max_days": "whole"}
    default_level = "hard"
    ordered = (("first_period", "last_period"),)
    classes: tuple[str, ...] = ()
    first_period: int = 7
    last_period: int | None = None
    max_days: int = 1
