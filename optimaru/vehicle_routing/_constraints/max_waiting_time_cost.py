from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxWaitingTimeCost(EnterpriseConstraint):
    """Enterprise: waiting before a time window opens, beyond a limit. Default: soft, weight 1."""

    name = "max_waiting_time_cost"
    label_en = "Waiting time limit"
    label_ko = "대기 시간 제한"
    description_en = (
        "Seconds a vehicle waits at a stop for its time window to open, beyond max_seconds per stop. One unit "
        "of cost is one second over; 0 means no stop makes the driver wait longer than the limit."
    )
    description_ko = (
        "방문지에서 시간 창이 열리기를 기다린 시간 가운데 방문마다 max_seconds를 넘긴 시간(초)입니다. 초과한 1초가 "
        "비용 1이며, 0이면 어느 방문지에서도 한도보다 오래 기다리지 않습니다."
    )
    kinds = {"max_seconds": "amount"}
    max_seconds: float = 1800.0
