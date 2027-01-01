from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class SiteChangeRestCost(_Scoped, EnterpriseConstraint):
    """Enterprise: too little time between two shifts at different locations. Default: hard, weight 1."""

    name = "site_change_rest_cost"
    label_en = "Time to change sites"
    label_ko = "근무지 이동 시간"
    description_en = (
        "For each pair of an employee's consecutive shifts (by start time) at different locations, the minutes "
        "the gap between the end of the first and the start of the second falls short of min_minutes (default "
        "60), the time to travel between sites; overlapping shifts are short by all of min_minutes. One unit "
        "of cost is one missing minute; 0 means every change of site leaves at least min_minutes."
    )
    description_ko = (
        "직원의 (시작 시각 순으로) 이어진 두 근무의 위치가 다를 때, 앞 근무의 끝과 뒤 근무의 시작 사이가 "
        "min_minutes(기본 60분, 근무지 사이 이동 시간)에 모자라는 시간(분)입니다. 겹치는 두 근무는 min_minutes 전부가 "
        "모자란 것으로 계산합니다. 모자란 1분이 비용 1이며, 0이면 근무지를 옮길 때마다 min_minutes 이상의 여유가 "
        "있습니다."
    )
    default_level = "hard"
    bounds = {"min_minutes": {"ge": 1}}
    min_minutes: int = 60
