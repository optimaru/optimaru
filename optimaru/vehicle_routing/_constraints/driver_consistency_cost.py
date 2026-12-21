from dataclasses import dataclass

from ..._constraint import EnterpriseConstraint


@dataclass(frozen=True)
class DriverConsistencyCost(EnterpriseConstraint):
    """Enterprise: visits served by a different vehicle than last time. Default: soft, weight 1."""

    name = "driver_consistency_cost"
    label_en = "Driver consistency"
    label_ko = "담당 기사 유지"
    description_en = (
        "Visits served by another vehicle than the one listed for them in previous_vehicle, so that customers "
        "keep the driver they know. One unit of cost is one such visit; 0 means every listed visit keeps its "
        "vehicle."
    )
    description_ko = (
        "previous_vehicle에 적힌 차량이 아닌 다른 차량이 맡은 방문을 셉니다. 고객이 익숙한 기사를 계속 만나게 합니다. "
        "그런 방문 하나가 비용 1이며, 0이면 적힌 방문이 모두 같은 차량에 남습니다."
    )
    kinds = {"previous_vehicle": "index_pairs"}
    previous_vehicle: tuple[tuple[int, int], ...] = ()  # (visit, vehicle)
