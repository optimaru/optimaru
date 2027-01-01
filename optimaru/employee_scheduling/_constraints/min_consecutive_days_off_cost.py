from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class MinConsecutiveDaysOffCost(_Scoped, EnterpriseConstraint):
    """Enterprise: runs of days off shorter than `value`. Default: soft, weight 1."""

    name = "min_consecutive_days_off_cost"
    label_en = "Min consecutive days off"
    label_ko = "최소 연속 휴무일"
    description_en = (
        "For each run of days off between two worked days, the days it falls short of value (default 2), so "
        "that time off comes in blocks and not as single days. Days off before the first and after the last "
        "worked day are not judged. One unit of cost is one missing day; 0 means every break lasts at least "
        "value days."
    )
    description_ko = (
        "근무일 사이에 낀 휴무일 묶음마다 value(기본 2)에 모자라는 일수입니다. 휴무가 하루씩 흩어지지 않고 이어지게 합니다. "
        "첫 근무일 앞과 마지막 근무일 뒤의 휴무는 따지지 않습니다. 모자란 하루가 비용 1이며, 0이면 모든 휴무가 value일 "
        "이상 이어집니다."
    )
    bounds = {"value": {"ge": 1}}
    value: int = 2
