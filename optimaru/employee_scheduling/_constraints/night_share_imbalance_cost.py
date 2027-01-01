from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class NightShareImbalanceCost(_Scoped, EnterpriseConstraint):
    """Enterprise: the spread of night shifts across employees (global). Default: soft, weight 1."""

    name = "night_share_imbalance_cost"
    label_en = "Fair nights"
    label_ko = "야간 근무 공평성"
    description_en = (
        "The gap between the employee with the most night shifts and the one with the fewest. A night shift "
        "starts at or after night_start_minute or before night_end_minute. One unit of cost is one night "
        "shift; 0 means everyone works as many nights."
    )
    description_ko = (
        "야간 근무가 가장 많은 직원과 가장 적은 직원의 차이입니다. 야간 근무는 night_start_minute 이후나 "
        "night_end_minute 전에 시작하는 근무입니다. 야간 근무 하나가 비용 1이며, 0이면 모두 같은 수의 야간 근무를 맡습니다."
    )
    kinds = {"night_start_minute": "minute", "night_end_minute": "minute"}
    night_start_minute: int = 1260
    night_end_minute: int = 300
