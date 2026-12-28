from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class UndesiredDayCost(_Scoped):
    """Minutes worked on the employee's undesired days, or 1 per such shift with `per_day`. Default: soft, weight
    1.
    """

    name = "undesired_day_cost"
    label_en = "Undesired day"
    label_ko = "기피일 근무"
    description_en = (
        "Minutes of assigned shifts on a day the employee asked to avoid, or with per_day one per such shift "
        "(pinned shifts are not counted). "
        "One unit of cost is one minute (one shift with per_day); 0 means nobody works on a day they wanted off."
    )
    description_ko = (
        "직원이 피하고 싶다고 한 날에 배정된 근무 시간을 분 단위로 더하고, per_day이면 그런 근무를 하나씩 셉니다"
        "(고정 근무는 세지 않습니다). "
        "1분(per_day이면 근무 하나)이 비용 1이며, 0이면 아무도 기피일에 일하지 않습니다."
    )
    per_day: bool = False
