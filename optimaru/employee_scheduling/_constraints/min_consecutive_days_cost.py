from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class MinConsecutiveDaysCost(_Scoped):
    """Shortfall below `value` of any run of consecutive worked days ("if you work,
    work at least `value` days in a row"). Default: soft, weight 1."""

    name = "min_consecutive_days_cost"
    label_en = "Min consecutive work days"
    label_ko = "최소 연속 근무일"
    description_en = (
        "Shortfall below value (default 2) of each run of consecutive worked days; "
        "a run that reaches the last scheduled day is waived. "
        "One unit of cost is one day short; 0 means every stretch of work lasts at least value days."
    )
    description_ko = (
        "연속 근무 묶음이 value(기본 2)일보다 짧을 때 모자란 일수를 더합니다. "
        "계획 기간의 마지막 날까지 이어지는 묶음은 제외합니다. "
        "모자란 하루가 비용 1이며, 0이면 모든 연속 근무가 value일 이상입니다."
    )
    bounds = {"value": {"ge": 1}}
    value: int = 2
