from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class MinWeeklyRestDaysCost(_Scoped):
    """Worked days beyond ``7 - value`` in a calendar week (7-day blocks from day 0), so that `value` days are
    free. Default: hard, weight 1.
    """

    name = "min_weekly_rest_days_cost"
    in_defaults = False
    label_en = "Min rest days per week"
    label_ko = "주간 최소 휴무일"
    description_en = (
        "Worked days beyond 7 - value in each calendar week of 7 days from day 0, "
        "that is fewer than value (default 1) days off; a day counts once even with several shifts. "
        "One unit of cost is one worked day too many; 0 means every week leaves value days off."
    )
    description_ko = (
        "0일부터 7일씩 나눈 주마다 근무일이 7 - value일을 넘는 일수, 즉 휴무일이 value(기본 1)일보다 모자란 "
        "일수를 더합니다. 하루에 근무가 여럿이어도 하루로 계산합니다. "
        "한도를 넘은 근무일 하루가 비용 1이며, 0이면 모든 주에 value일 이상 쉽니다."
    )
    bounds = {"value": {"ge": 0, "le": 7}}
    value: int = 1
