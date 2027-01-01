from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint
from ._common import _Scoped


@dataclass(frozen=True)
class MaxConsecutiveNightsCost(_Scoped, EnterpriseConstraint):
    """Enterprise: nights beyond `value` in a row. Default: hard, weight 1."""

    name = "max_consecutive_nights_cost"
    label_en = "Max consecutive nights"
    label_ko = "최대 연속 야간 근무"
    description_en = (
        "Nights beyond value (default 3) in each run of consecutive night shifts. A night shift starts at or "
        "after night_start_minute or before night_end_minute (minutes of the day; defaults 21:00 and 05:00). "
        "One unit of cost is one night too many; 0 means nobody works more than value nights in a row."
    )
    description_ko = (
        "연속 야간 근무 묶음마다 value(기본 3)를 넘는 밤의 수입니다. 야간 근무는 night_start_minute 이후나 "
        "night_end_minute 전에 시작하는 근무입니다(하루 중 분, 기본 21:00과 05:00). 초과한 밤 하나가 비용 1이며, "
        "0이면 아무도 야간 근무를 value번보다 많이 연속으로 하지 않습니다."
    )
    kinds = {"night_start_minute": "minute", "night_end_minute": "minute"}
    default_level = "hard"
    bounds = {"value": {"ge": 1}}
    value: int = 3
    night_start_minute: int = 1260
    night_end_minute: int = 300
