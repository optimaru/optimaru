from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class WaitingTimeCost(EnterpriseConstraint):
    """Enterprise: every second a vehicle waits at a stop. Default: soft, weight 1."""

    name = "waiting_time_cost"
    label_en = "Waiting time"
    label_ko = "대기 시간"
    description_en = (
        "Seconds the vehicles wait at stops between arriving and starting service, times the vehicle's rate "
        "(rate for every vehicle, or per_vehicle), so that idle time is priced apart from driving. One unit of "
        "cost is one second waited at rate 1; 0 means every service starts on arrival."
    )
    description_ko = (
        "차량이 방문지에 도착해 서비스를 시작할 때까지 기다린 시간(초)에 차량의 단가(모든 차량에 rate, 또는 "
        "per_vehicle)를 곱해 더합니다. 대기 시간의 비용을 운전 시간과 따로 정할 때 씁니다. 단가 1에서 기다린 1초가 "
        "비용 1이며, 0이면 모든 서비스가 도착하자마자 시작됩니다."
    )
    kinds = {"rate": "amount", "per_vehicle": "index_numbers"}
    rate: float = 1.0
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, rate)
