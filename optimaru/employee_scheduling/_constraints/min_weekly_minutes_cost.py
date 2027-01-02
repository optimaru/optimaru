from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class MinWeeklyMinutesCost(_Scoped):
    """Minutes missing to `minutes` in every calendar week of the schedule (7-day blocks from `week_anchor`); a
    week without work costs all of them. Default: soft, weight 1.
    """

    name = "min_weekly_minutes_cost"
    in_defaults = False
    label_en = "Min minutes per week"
    label_ko = "주간 최소 근무 시간"
    description_en = (
        "Shortfall below minutes (default 480) in every calendar week of 7 days from week_anchor (default day 0); "
        "an idle week costs the full amount. "
        "One unit of cost is one minute short; 0 means everyone reaches the weekly minimum."
    )
    description_ko = (
        "week_anchor(기본 0일)부터 7일씩 나눈 모든 주에서 배정 시간이 minutes(기본 480분)에 못 미치는 분을 "
        "더합니다. 근무가 없는 주는 minutes 전체를 더합니다. "
        "모자란 1분이 비용 1이며, 0이면 모두 주간 최소 시간을 채웁니다."
    )
    bounds = {"minutes": {"ge": 0}}
    minutes: int = 8 * 60
    week_anchor: int = 0
