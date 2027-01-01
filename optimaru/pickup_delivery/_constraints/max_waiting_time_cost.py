from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxWaitingTimeCost(EnterpriseConstraint):
    """Enterprise: waiting before a time window opens, beyond a limit. Default: soft, weight 1."""

    name = "max_waiting_time_cost"
    label_en = "Waiting time limit"
    label_ko = "대기 시간 제한"
    description_en = (
        "Seconds a vehicle waits at a stop for its time window to open, beyond max_seconds per stop. Waiting "
        "with a load on board is counted with_load_factor times. One unit of cost is one second over; 0 means "
        "no stop makes the driver wait longer than the limit."
    )
    description_ko = (
        "정차지에서 시간 창이 열리기를 기다린 시간 가운데 정차마다 max_seconds를 넘긴 시간(초)입니다. 짐을 실은 채 "
        "기다린 시간은 with_load_factor배로 계산합니다. 초과한 1초가 비용 1이며, 0이면 어느 정차지에서도 한도보다 오래 "
        "기다리지 않습니다."
    )
    kinds = {"max_seconds": "amount", "with_load_factor": "amount"}
    max_seconds: float = 1800.0
    with_load_factor: float = 1.0
