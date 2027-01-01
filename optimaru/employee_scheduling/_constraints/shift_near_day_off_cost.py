from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class ShiftNearDayOffCost(_Scoped, EnterpriseConstraint):
    """Enterprise: late shifts before, early shifts after a requested day off. Default: soft, weight 1."""

    name = "shift_near_day_off_cost"
    label_en = "Protect requested days off"
    label_ko = "휴무 요청일 앞뒤 보호"
    description_en = (
        "Shifts that eat into a day off the employee asked for: a shift on the day before that starts at or "
        "after late_start_minute, or one on the day after that starts before early_start_minute (minutes of "
        "the day; defaults 18:00 and 08:00). The days off are the employee's unavailable days, undesired days "
        "or both (days). One unit of cost is one such shift, counted once; 0 means no requested day off has a "
        "late shift before it or an early one after it."
    )
    description_ko = (
        "직원이 요청한 휴무일과 너무 가까운 근무의 수입니다. 휴무일 전날 late_start_minute 이후에 시작하는 근무, 또는 "
        "다음 날 early_start_minute 전에 시작하는 근무입니다(하루 중 분, 기본 18:00과 08:00). 휴무일은 직원의 근무 "
        "불가일(unavailable), 기피일(undesired), 또는 둘 다(both)이며 days로 고릅니다. 그런 근무 하나가 비용 1이고 "
        "한 번만 계산합니다. 0이면 요청한 휴무일 앞에 늦은 근무도, 뒤에 이른 근무도 없습니다."
    )
    kinds = {
        "late_start_minute": "minute",
        "early_start_minute": "minute",
        "days": ("both", "unavailable", "undesired"),
    }
    late_start_minute: int = 1080
    early_start_minute: int = 480
    days: str = "both"
