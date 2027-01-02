from dataclasses import dataclass

from ._common import _EsConstraint


@dataclass(frozen=True)
class WeeklyMinutesGapCost(_EsConstraint):
    """Per calendar week, the minutes of the busiest employee minus those of the least busy, beyond
    `tolerance_minutes`, in hours. Everyone is compared; one total. Default: soft, weight 1.
    """

    name = "weekly_minutes_gap_cost"
    in_defaults = False
    label_en = "Weekly hours gap"
    label_ko = "주간 근무 시간 격차"
    description_en = (
        "Per calendar week of 7 days from day 0, the gap between the busiest and the least busy employee's assigned "
        "minutes beyond tolerance_minutes (default 120), in hours, summed over the weeks; everyone is compared, "
        "so an idle employee counts as 0. One unit of cost is one hour of excess gap; 0 means every week is within "
        "tolerance."
    )
    description_ko = (
        "0일부터 7일씩 나눈 주마다 가장 많이 일한 직원과 가장 적게 일한 직원의 배정 시간 차이가 "
        "tolerance_minutes(기본 120분)를 넘는 만큼을 시간 단위로 바꿔 모든 주에 대해 더합니다. 모든 직원을 "
        "비교하므로 일이 없는 직원은 0으로 계산합니다. 초과 격차 1시간이 비용 1이며, 0이면 모든 주가 허용 범위 안에 "
        "있습니다."
    )
    bounds = {"tolerance_minutes": {"ge": 0}}
    tolerance_minutes: int = 120
