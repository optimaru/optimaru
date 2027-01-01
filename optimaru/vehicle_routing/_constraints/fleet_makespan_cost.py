from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class FleetMakespanCost(EnterpriseConstraint):
    """Enterprise: how long the whole operation takes. Default: soft, weight 1."""

    name = "fleet_makespan_cost"
    label_en = "Fleet completion time"
    label_ko = "전체 작업 완료 시간"
    description_en = (
        "Seconds from the earliest departure to the latest route end over the vehicles that serve a visit, so "
        "that the whole day's work is finished as early as possible. One unit of cost is one second; 0 means "
        "no vehicle goes out."
    )
    description_ko = (
        "방문을 맡은 차량들 가운데 가장 이른 출발부터 가장 늦은 경로 종료까지 걸린 시간(초)입니다. 하루 전체 작업을 "
        "가능한 한 일찍 끝내게 합니다. 1초가 비용 1이며, 0이면 운행하는 차량이 없습니다."
    )
