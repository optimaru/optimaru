from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class MaxDistinctLocationsCost(_Scoped, EnterpriseConstraint):
    """Enterprise: more locations per period than `value`. Default: soft, weight 1."""

    name = "max_distinct_locations_cost"
    label_en = "Locations per period"
    label_ko = "기간별 근무 위치 수"
    description_en = (
        "Per employee and period (a day, a week of seven days from day 0, or the whole schedule), the distinct "
        "locations of their shifts beyond value (default 1), for continuity at one site or ward. One unit of "
        "cost is one location too many in one period; 0 means nobody works at more than value locations in a "
        "period."
    )
    description_ko = (
        "직원별·기간별(하루 day, 0일째부터 7일씩의 주 week, 일정 전체 horizon)로 근무 위치의 가짓수가 value(기본 1)를 "
        "넘는 만큼입니다. 한 사업장이나 병동에 계속 배치하려 할 때 씁니다. 한 기간에 초과한 위치 하나가 비용 1이며, "
        "0이면 아무도 한 기간에 value곳보다 많은 위치에서 일하지 않습니다."
    )
    kinds = {"period": ("week", "day", "horizon")}
    bounds = {"value": {"ge": 1}}
    value: int = 1
    period: str = "week"
