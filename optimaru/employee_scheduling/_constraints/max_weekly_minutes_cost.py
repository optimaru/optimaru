from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class MaxWeeklyMinutesCost(_Scoped):
    """Assigned minutes beyond `minutes` in any calendar week (7-day blocks from
    `week_anchor`; a shift counts fully in its start week). 2400 = a 40-hour week.
    Default: hard, weight 1."""

    name = "max_weekly_minutes_cost"
    label_en = "Max minutes per week"
    label_ko = "주간 최대 근무 시간"
    description_en = (
        "Assigned minutes beyond minutes (default 2400, a 40-hour week) in each calendar week of 7 days "
        "from week_anchor (default day 0). One unit of cost is one minute over; 0 means no week is over the limit."
    )
    description_ko = (
        "week_anchor(기본 0일)부터 7일씩 나눈 주마다 배정 시간이 minutes(기본 2400분, 주 40시간)를 넘는 분을 "
        "더합니다. 초과한 1분이 비용 1이며, 0이면 한도를 넘는 주가 없습니다."
    )
    bounds = {"minutes": {"ge": 0}}
    minutes: int = 40 * 60
    # An engine day index on a week boundary; the 7-day blocks align to it.
    week_anchor: int = 0
