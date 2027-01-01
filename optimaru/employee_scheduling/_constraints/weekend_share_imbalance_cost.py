from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class WeekendShareImbalanceCost(_Scoped, EnterpriseConstraint):
    """Enterprise: the spread of worked weekends across employees (global). Default: soft, weight 1."""

    name = "weekend_share_imbalance_cost"
    label_en = "Fair weekends"
    label_ko = "주말 근무 공평성"
    description_en = (
        "The gap between the employee who works the most weekends and the one who works the fewest (a weekend "
        "counts when any shift falls on its Saturday or Sunday; first_weekday says which weekday day 0 is, "
        "0 = Monday). One unit of cost is one weekend; 0 means everyone works as many weekends."
    )
    description_ko = (
        "주말 근무가 가장 많은 직원과 가장 적은 직원의 차이입니다. 토요일이나 일요일에 근무가 하나라도 있으면 그 "
        "주말은 일한 주말로 계산합니다(first_weekday는 0일째의 요일, 0 = 월요일). 주말 하나가 비용 1이며, 0이면 모두 "
        "같은 수의 주말을 일합니다."
    )
    bounds = {"first_weekday": {"ge": 0, "le": 6}}
    first_weekday: int = 0
