from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class IdenticalWeekendShiftCost(_Scoped, EnterpriseConstraint):
    """Enterprise: weekends whose Saturday and Sunday shifts differ. Default: soft, weight 1."""

    name = "identical_weekend_shift_cost"
    label_en = "Same shift on both weekend days"
    label_ko = "주말 양일 같은 근무"
    description_en = (
        "Weekends an employee works on both days where Saturday's and Sunday's shifts are not the same kind: "
        "they differ in location or in start time of day (first_weekday: the weekday of day 0, 0 = Monday). "
        "One unit of cost is one such weekend; 0 means every fully worked weekend keeps one kind of shift."
    )
    description_ko = (
        "직원이 토요일과 일요일 모두 일한 주말 가운데 두 날의 근무가 같은 종류가 아닌 주말의 수입니다. 근무 위치나 "
        "하루 중 시작 시각이 다르면 다른 종류입니다(first_weekday는 0일째의 요일, 0 = 월요일). 그런 주말 하나가 비용 "
        "1이며, 0이면 양일 모두 일한 주말은 한 종류의 근무로만 채워집니다."
    )
    bounds = {"first_weekday": {"ge": 0, "le": 6}}
    first_weekday: int = 0
