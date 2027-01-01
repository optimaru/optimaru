from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class MinRestCost(_Scoped):
    """Minutes of rest missing to `min_gap_minutes` (default 600 = 10 hours) between two shifts of one employee.
    Default: hard, weight 1.
    """

    name = "min_rest_cost"
    label_en = "Minimum rest"
    label_ko = "최소 휴식"
    description_en = (
        "Rest shortfall below min_gap_minutes (default 600, ten hours) between two shifts of the same employee, "
        "summed over all pairs; a zero gap counts. "
        "One unit of cost is one minute short; 0 means every two shifts are far enough apart."
    )
    description_ko = (
        "같은 직원의 두 근무 사이 휴식이 min_gap_minutes(기본 600분, 10시간)보다 모자란 시간을 "
        "모든 쌍에 대해 분 단위로 더합니다. 간격이 0이어도 계산에 포함합니다. "
        "모자란 1분이 비용 1이며, 0이면 모든 근무 사이에 충분한 휴식이 있습니다."
    )
    bounds = {"min_gap_minutes": {"ge": 0}}
    min_gap_minutes: int = 600
