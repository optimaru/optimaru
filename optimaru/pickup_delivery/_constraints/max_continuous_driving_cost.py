from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxContinuousDrivingCost(EnterpriseConstraint):
    """Enterprise: driving without a long enough rest. Default: hard, weight 1."""

    name = "max_continuous_driving_cost"
    label_en = "Continuous driving limit"
    label_ko = "연속 운전 제한"
    description_en = (
        "Seconds a driver drives beyond max_driving_seconds since the last rest of at least min_rest_seconds "
        "(waiting at a stop for its window to open). The defaults are four and a half hours and 45 minutes. "
        "One unit of cost is one second over; 0 means no driver drives longer than the limit without resting."
    )
    description_ko = (
        "마지막으로 min_rest_seconds 이상 쉰 뒤로 max_driving_seconds를 넘겨 운전한 시간(초)입니다. 정차지에서 시간 "
        "창을 기다린 시간을 휴식으로 봅니다. 기본값은 운전 4시간 30분, 휴식 45분입니다. 초과한 1초가 비용 1이며, "
        "0이면 아무도 쉬지 않고 한도보다 오래 운전하지 않습니다."
    )
    kinds = {"max_driving_seconds": "positive", "min_rest_seconds": "positive"}
    default_level = "hard"
    max_driving_seconds: float = 16200.0
    min_rest_seconds: float = 2700.0
