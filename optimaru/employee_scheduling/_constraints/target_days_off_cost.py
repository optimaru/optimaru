from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class TargetDaysOffCost(_Scoped):
    """Days off missing to `min_count` among `target_days` (day indices, for example weekends and holidays).
    Default: soft, weight 1.
    """

    name = "target_days_off_cost"
    in_defaults = False
    label_en = "Target days off"
    label_ko = "지정 휴무일"
    description_en = (
        "Per employee, at least min_count of target_days (day indices such as weekends and holidays) should be off; "
        "the cost is the shortfall. "
        "One unit of cost is one target day off missing; 0 means everyone gets enough of them off."
    )
    description_ko = (
        "직원마다 target_days(주말이나 공휴일 같은 날짜 번호) 가운데 적어도 min_count일은 쉬어야 하며, "
        "모자란 일수를 더합니다. "
        "모자란 휴무일 하루가 비용 1이며, 0이면 모두 충분히 쉽니다."
    )
    bounds = {"min_count": {"ge": 0}}
    target_days: tuple[int, ...] = ()
    min_count: int = 0
