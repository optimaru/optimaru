from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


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
        "previous_vehicle에 지정된 차량이 아닌 다른 차량이 맡은 방문의 수입니다. 고객을 늘 같은 기사가 담당하게 "
        "합니다. 그런 방문 하나가 비용 1이며, 0이면 지정된 방문을 모두 이전과 같은 차량이 맡습니다."
    )
    kinds = {"previous_vehicle": "index_pairs"}
    previous_vehicle: tuple[tuple[int, int], ...] = ()  # (visit, vehicle)
