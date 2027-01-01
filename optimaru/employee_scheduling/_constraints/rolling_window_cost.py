from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class RollingWindowCost(_Scoped, EnterpriseConstraint):
    """Enterprise: work beyond `max_amount` in any `window_days` consecutive days. Default: hard, weight 1."""

    name = "rolling_window_cost"
    label_en = "Rolling window limit"
    label_ko = "연속 기간별 근무 한도"
    description_en = (
        "For every run of window_days consecutive days of the schedule (not only calendar weeks), the amount "
        "an employee works beyond max_amount in the chosen measure: minutes worked, days worked or shifts (a "
        "shift counts on the day it starts). The windows slide one day at a time from day 0 to the last day a "
        "shift starts on; a schedule shorter than window_days is one window. One unit of cost is one unit of "
        "the measure over, in one window; 0 means no window is over the limit."
    )
    description_ko = (
        "일정의 연속한 window_days일 구간마다(달력 주가 아니라 모든 구간), 직원이 고른 기준으로 max_amount를 넘겨 일한 "
        "양입니다. 기준은 근무 분(minutes), 근무 일수(days), 근무 수(shifts)이며 근무는 시작하는 날의 근무로 "
        "계산합니다. 구간은 0일째부터 마지막 근무가 시작하는 날까지 하루씩 옮겨 가며, 일정이 window_days보다 짧으면 "
        "구간은 하나입니다. 한 구간에서 기준 1단위(1분, 하루, 근무 하나) 초과가 비용 1이며, 0이면 어느 구간도 한도를 "
        "넘지 않습니다."
    )
    kinds = {"measure": ("minutes", "days", "shifts")}
    default_level = "hard"
    bounds = {"window_days": {"ge": 1}, "max_amount": {"ge": 0}}
    measure: str = "minutes"
    window_days: int = 7
    max_amount: int = 2880
