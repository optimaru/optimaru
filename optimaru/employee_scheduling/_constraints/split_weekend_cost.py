from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class SplitWeekendCost(_Scoped, EnterpriseConstraint):
    """Enterprise: weekends with only one of the two days worked. Default: soft, weight 1."""

    name = "split_weekend_cost"
    label_en = "Whole weekends"
    label_ko = "주말 이틀 모두 근무 또는 휴무"
    description_en = (
        "Weekends an employee works on exactly one of Saturday and Sunday, so that a weekend is either worked "
        "or free as a whole (first_weekday: the weekday of day 0, 0 = Monday). One unit of cost is one split "
        "weekend; 0 means nobody has a weekend cut in half."
    )
    description_ko = (
        "토요일과 일요일 가운데 하루만 일한 주말의 수입니다. 주말을 통째로 일하거나 통째로 쉬게 합니다(first_weekday는 "
        "0일째의 요일, 0 = 월요일). 하루만 일한 주말 하나가 비용 1이며, 0이면 모두 주말 이틀을 다 일하거나 다 쉽니다."
    )
    bounds = {"first_weekday": {"ge": 0, "le": 6}}
    first_weekday: int = 0
