from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class MaxConsecutiveDaysCost(_Scoped):
    """Days beyond `value` in any run of consecutive worked days (value=6: "at most 6
    days in a row"). Default: hard, weight 1."""

    name = "max_consecutive_days_cost"
    label_en = "Max consecutive work days"
    label_ko = "최대 연속 근무일"
    description_en = (
        "Days beyond value (default 6) in each run of consecutive worked days; "
        "a day counts once even with several shifts. "
        "One unit of cost is one day too many; 0 means nobody works more than value days in a row."
    )
    description_ko = (
        "연속으로 일한 날이 value(기본 6)를 넘는 일수를 근무 묶음마다 더합니다. "
        "하루에 근무가 여럿이어도 하루로 셉니다. "
        "초과한 하루가 비용 1이며, 0이면 아무도 value일보다 길게 연속 근무하지 않습니다."
    )
    bounds = {"value": {"ge": 1}}
    value: int = 6
