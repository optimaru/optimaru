from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class MaxConsecutiveWeekendsCost(_Scoped, EnterpriseConstraint):
    """Enterprise: worked weekends in a row beyond `value`. Default: soft, weight 1."""

    name = "max_consecutive_weekends_cost"
    label_en = "Max consecutive weekends"
    label_ko = "최대 연속 주말 근무"
    description_en = (
        "Weekends beyond value (default 2) in each run of worked weekends that follow one another week after "
        "week (a weekend counts when any shift starts on its Saturday or Sunday; first_weekday: the weekday of "
        "day 0, 0 = Monday). One unit of cost is one weekend too many; 0 means nobody works more than value "
        "weekends in a row."
    )
    description_ko = (
        "매주 이어지는 주말 근무 묶음마다 value(기본 2)를 넘는 주말의 수입니다. 토요일이나 일요일에 시작하는 근무가 "
        "하나라도 있으면 그 주말은 일한 주말로 계산합니다(first_weekday는 0일째의 요일, 0 = 월요일). 초과한 주말 "
        "하나가 비용 1이며, 0이면 아무도 value주보다 길게 연속으로 주말에 일하지 않습니다."
    )
    bounds = {"value": {"ge": 1}, "first_weekday": {"ge": 0, "le": 6}}
    value: int = 2
    first_weekday: int = 0
