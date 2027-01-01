from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class PlannedArrivalDeviationCost(EnterpriseConstraint):
    """Enterprise: visits that move away from the time promised. Default: soft, weight 1."""

    name = "planned_arrival_deviation_cost"
    label_en = "Promised time"
    label_ko = "약속 시각 유지"
    description_en = (
        "Seconds between the start of a visit's service and the time already promised for it (planned: visit, "
        "seconds on the plan's clock), beyond tolerance_seconds either way, so that a re-plan keeps the "
        "appointments customers were told. An unassigned visit is not counted. One unit of cost is one second "
        "off; 0 means every listed visit starts when it was promised."
    )
    description_ko = (
        "방문의 서비스 시작이 이미 약속한 시각(planned: 방문, 계획과 같은 기준의 초)에서 tolerance_seconds를 넘겨 "
        "앞뒤로 벗어난 시간(초)입니다. 계획을 다시 세워도 고객에게 알린 시각을 지키게 합니다. 배정되지 않은 방문은 "
        "제외합니다. 벗어난 1초가 비용 1이며, 0이면 지정한 방문이 모두 약속한 시각에 시작합니다."
    )
    kinds = {"planned": "index_numbers", "tolerance_seconds": "amount"}
    planned: tuple[tuple[int, float], ...] = ()
    tolerance_seconds: float = 0.0
