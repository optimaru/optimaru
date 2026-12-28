from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class DesiredDayCost(_Scoped):
    """Reward: minus the minutes worked on the employee's desired days, or minus 1 per such shift with `per_day`.
    Never hard. Default: soft, weight 1.
    """

    name = "desired_day_cost"
    label_en = "Desired day"
    label_ko = "희망일 근무"
    description_en = (
        "A reward: minus the minutes of assigned shifts on a day the employee asked to work, "
        "or with per_day minus one per such shift (pinned shifts are not counted). "
        "The raw cost is never positive; 0 means no desired day is worked. It cannot be made hard."
    )
    description_ko = (
        "보상 항목입니다. 직원이 일하고 싶다고 한 날에 배정된 근무 시간(per_day이면 근무 수)을 음수로 더합니다(고정 "
        "근무는 세지 않습니다). 원시 비용은 0 이하이며, 0이면 희망일에 배정된 근무가 없습니다. 하드 제약으로 바꿀 수 "
        "없습니다."
    )
    per_day: bool = False
