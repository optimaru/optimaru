from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class MaxTotalMinutesCost(_Scoped, EnterpriseConstraint):
    """Enterprise: minutes beyond `value` over the whole schedule. Default: hard, weight 1."""

    name = "max_total_minutes_cost"
    label_en = "Max hours in the period"
    label_ko = "기간 최대 근무 시간"
    description_en = (
        "Minutes an employee works beyond value (default 9600, 160 hours) over the whole schedule, such as a "
        "monthly contract limit. One unit of cost is one minute over; 0 means nobody works more than value "
        "minutes in the period."
    )
    description_ko = (
        "직원이 일정 전체에서 value(기본 9600분, 160시간)를 넘겨 일한 시간(분)입니다. 월 계약 시간 같은 한도에 "
        "씁니다. 초과한 1분이 비용 1이며, 0이면 아무도 기간 동안 value분보다 많이 일하지 않습니다."
    )
    default_level = "hard"
    bounds = {"value": {"ge": 1}}
    value: int = 9600
