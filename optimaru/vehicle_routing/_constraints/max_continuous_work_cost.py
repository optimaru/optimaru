from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxContinuousWorkCost(EnterpriseConstraint):
    """Enterprise: working too long without a rest. Default: hard, weight 1."""

    name = "max_continuous_work_cost"
    label_en = "Continuous work limit"
    label_ko = "연속 근무 한도"
    description_en = (
        "Seconds a driver works (driving and service together) beyond max_work_seconds since the last rest of "
        "at least min_rest_seconds (a break, or waiting at a stop). The defaults are six hours and 30 minutes. "
        "One unit of cost is one second over; 0 means no driver works longer than the limit without resting."
    )
    description_ko = (
        "마지막으로 min_rest_seconds 이상 쉰 뒤(휴게 또는 방문지 대기)로 max_work_seconds를 넘겨 일한 시간(초)입니다. "
        "운전 시간과 서비스 시간을 모두 포함합니다. 기본값은 근무 6시간, 휴식 30분입니다. 초과한 1초가 비용 1이며, "
        "0이면 누구도 쉬지 않고 한도보다 오래 일하지 않습니다."
    )
    kinds = {"max_work_seconds": "positive", "min_rest_seconds": "positive"}
    default_level = "hard"
    max_work_seconds: float = 21600.0
    min_rest_seconds: float = 1800.0
