from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class WeeklyContinuousRestCost(_Scoped, EnterpriseConstraint):
    """Enterprise: weeks without a long enough uninterrupted rest. Default: hard, weight 1."""

    name = "weekly_continuous_rest_cost"
    label_en = "Weekly uninterrupted rest"
    label_ko = "주간 연속 휴식"
    description_en = (
        "Per employee and whole week (seven days from day 0, up to the last day a shift starts on; a shorter "
        "last week is left out), the minutes by which the longest stretch without work inside the week falls "
        "short of min_minutes (default 2100: 24 hours plus 11 hours of daily rest). One unit of cost is one "
        "missing minute; 0 means every week holds one rest of at least min_minutes."
    )
    description_ko = (
        "직원별·온전한 주별(0일째부터 7일씩, 마지막 근무가 시작하는 날까지; 7일이 안 되는 마지막 주는 뺍니다)로, 그 "
        "주 안에서 일하지 않은 가장 긴 구간이 min_minutes(기본 2100분: 24시간 + 일일 휴식 11시간)에 모자라는 "
        "시간(분)입니다. 모자란 1분이 비용 1이며, 0이면 모든 주에 min_minutes 이상 이어진 휴식이 한 번은 있습니다."
    )
    default_level = "hard"
    bounds = {"min_minutes": {"ge": 1, "le": 10080}}
    min_minutes: int = 2100
