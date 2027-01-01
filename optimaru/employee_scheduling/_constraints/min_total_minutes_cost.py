from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class MinTotalMinutesCost(_Scoped, EnterpriseConstraint):
    """Enterprise: minutes short of `value` over the whole schedule. Default: soft, weight 1."""

    name = "min_total_minutes_cost"
    label_en = "Min hours in the period"
    label_ko = "기간 최소 근무 시간"
    description_en = (
        "Minutes an employee's assigned work falls short of value (default 4800, 80 hours) over the whole "
        "schedule, such as contracted hours; an employee without any shift is short by value. One unit of "
        "cost is one missing minute; 0 means everyone reaches value minutes."
    )
    description_ko = (
        "직원의 배정 근무가 일정 전체에서 value(기본 4800분, 80시간)에 모자라는 시간(분)입니다. 계약 시간 같은 "
        "하한에 씁니다. 근무가 하나도 없는 직원은 value만큼 모자랍니다. 모자란 1분이 비용 1이며, 0이면 모두 "
        "value분을 채웁니다."
    )
    bounds = {"value": {"ge": 1}}
    value: int = 4800
