from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class MaxWorkingWeekendsCost(_Scoped, EnterpriseConstraint):
    """Enterprise: worked weekends beyond `value` over the schedule. Default: hard, weight 1."""

    name = "max_working_weekends_cost"
    label_en = "Max working weekends"
    label_ko = "최대 주말 근무 횟수"
    description_en = (
        "Weekends an employee works beyond value (default 2) over the whole schedule. A weekend counts when "
        "any shift starts on its Saturday or Sunday (first_weekday: the weekday of day 0, 0 = Monday). One "
        "unit of cost is one weekend too many; 0 means nobody works more than value weekends."
    )
    description_ko = (
        "직원이 일정 전체에서 value(기본 2)를 넘겨 일한 주말의 수입니다. 토요일이나 일요일에 시작하는 근무가 하나라도 "
        "있으면 그 주말은 일한 주말로 계산합니다(first_weekday는 0일째의 요일, 0 = 월요일). 초과한 주말 하나가 비용 "
        "1이며, 0이면 아무도 value번보다 많은 주말을 일하지 않습니다."
    )
    default_level = "hard"
    bounds = {"value": {"ge": 0}, "first_weekday": {"ge": 0, "le": 6}}
    value: int = 2
    first_weekday: int = 0
