from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MinStopsCost(EnterpriseConstraint):
    """Enterprise: used vehicles with too few stops. Default: soft, weight 1."""

    name = "min_stops_cost"
    label_en = "Minimum stops"
    label_ko = "최소 방문 수"
    description_en = (
        "Stops a used vehicle falls short of its minimum: min_stops for every vehicle, or a minimum of its own "
        "in per_vehicle. A vehicle with no visit is not counted, and reload stops are not stops. One unit of "
        "cost is one missing stop; 0 means every vehicle that goes out has enough stops to be worth sending."
    )
    description_ko = (
        "운행하는 차량의 방문 수가 최소치(모든 차량에 min_stops, 또는 per_vehicle의 차량별 값)에 모자란 수입니다. "
        "방문이 없는 차량은 제외하고, 재적재 지점은 방문 수에 포함하지 않습니다. 모자란 방문 하나가 비용 1이며, 0이면 "
        "운행하는 모든 차량이 최소치를 채웁니다."
    )
    kinds = {"min_stops": "count", "per_vehicle": "index_counts"}
    min_stops: int = 2
    per_vehicle: tuple[tuple[int, int], ...] = ()  # (vehicle, minimum stops)
