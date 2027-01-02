from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class MaxConsecutiveDaysOffCost(_Scoped):
    """Days beyond `value` in a run of days off between two worked days. Days off at the start and end of the
    schedule are not counted. Default: soft, weight 1.
    """

    name = "max_consecutive_days_off_cost"
    in_defaults = False
    label_en = "Max days off in a row"
    label_ko = "최대 연속 휴무일"
    description_en = (
        "Days beyond value (default 3) in each run of days off that lies between two worked days; "
        "off days at either end of the horizon do not count. "
        "One unit of cost is one day off too many; 0 means no gap between worked days is longer than value."
    )
    description_ko = (
        "두 근무일 사이에 낀 연속 휴무가 value(기본 3)일을 넘는 일수를 더합니다. "
        "계획 기간 양 끝의 휴무는 제외합니다. "
        "초과한 하루가 비용 1이며, 0이면 근무 사이 휴무가 value일보다 길지 않습니다."
    )
    bounds = {"value": {"ge": 1}}
    value: int = 3
