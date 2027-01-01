from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class ShiftStartVariationCost(_Scoped, EnterpriseConstraint):
    """Enterprise: how much an employee's start time moves within a week. Default: soft, weight 1."""

    name = "shift_start_variation_cost"
    label_en = "Stable start times"
    label_ko = "출근 시각 안정"
    description_en = (
        "Per employee and week (seven days from day 0), the minutes between the earliest and the latest start "
        "time of day of their shifts, so that a week keeps a regular rhythm. One unit of cost is one minute; 0 "
        "means everyone starts at the same time all week."
    )
    description_ko = (
        "직원별·주별(0일째부터 7일씩)로 근무 시작 시각 가운데 가장 이른 것과 가장 늦은 것의 차이(분)입니다. 한 주 "
        "동안 비슷한 시각에 출근하게 합니다. 1분이 비용 1이며, 0이면 모두 한 주 내내 같은 시각에 출근합니다."
    )
