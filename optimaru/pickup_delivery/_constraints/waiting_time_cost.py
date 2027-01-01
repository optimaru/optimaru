from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class WaitingTimeCost(EnterpriseConstraint):
    """Enterprise: every second a vehicle waits at a stop, at a rate per vehicle. Default: soft, weight 1."""

    name = "waiting_time_cost"
    label_en = "Waiting time"
    label_ko = "대기 시간"
    description_en = (
        "Seconds the vehicles wait at stops for a time window to open, each times its vehicle's rate (rate "
        "for every vehicle, or a rate of its own in per_vehicle), so that idle time is priced apart from "
        "driving. One unit of cost is one second waited at rate 1; 0 means no vehicle waits."
    )
    description_ko = (
        "차량이 정차지에서 시간 창이 열리기를 기다린 시간(초)에 그 차량의 단가(모든 차량에 같은 rate, 또는 "
        "per_vehicle의 차량별 값)를 곱합니다. 대기 시간의 비용을 운전 시간과 따로 정할 때 씁니다. 단가 1에서 1초 "
        "대기가 비용 1이며, 0이면 어느 차량도 기다리지 않습니다."
    )
    kinds = {"rate": "amount", "per_vehicle": "index_numbers"}
    rate: float = 1.0
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, rate)
