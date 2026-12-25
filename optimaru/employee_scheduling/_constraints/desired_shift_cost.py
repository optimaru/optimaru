from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class DesiredShiftCost(_Scoped):
    """Reward: minus 1 per assigned shift whose (day, location) the employee asked for
    in ``desired_shifts`` — the location must match, not just the day (raw <= 0;
    never hard). Default: soft, weight 1."""

    name = "desired_shift_cost"
    label_en = "Desired shift"
    label_ko = "희망 근무"
    description_en = (
        "A reward: minus one per assigned shift whose day and location the employee asked for (desired_shifts); "
        "another location on that day earns nothing. "
        "The raw cost is never positive; 0 means no wish is granted. It cannot be made hard."
    )
    description_ko = (
        "보상 항목입니다. 직원이 desired_shifts로 요청한 날짜와 장소가 모두 맞는 배정 근무마다 -1을 더합니다. 같은 "
        "날 다른 장소는 해당하지 않습니다. 원시 비용은 0 이하입니다. 값이 0이면 반영된 요청이 없습니다. 하드 "
        "제약으로 바꿀 수 없습니다."
    )
