from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MinStopsCost(EnterpriseConstraint):
    """Enterprise: stops a used vehicle falls short of a minimum. Default: soft, weight 1."""

    name = "min_stops_cost"
    label_en = "Minimum stops"
    label_ko = "최소 정차 수"
    description_en = (
        "Stops a vehicle that is used falls short of its minimum: min_stops for every vehicle, or a minimum "
        "of its own in per_vehicle, so that no driver is sent out for too little work. A vehicle without "
        "stops is not counted. One unit of cost is one missing stop; 0 means every used vehicle has enough."
    )
    description_ko = (
        "운행하는 차량의 정차 수가 최소치에 모자란 만큼입니다. 최소치는 모든 차량에 같은 min_stops이거나 per_vehicle에 "
        "지정한 차량별 값입니다. 일이 너무 적은 차량을 내보내지 않게 합니다. 정차지가 없는 차량은 제외합니다. 모자란 "
        "정차 1회가 비용 1이며, 0이면 운행하는 모든 차량이 최소치를 채웁니다."
    )
    kinds = {"min_stops": "whole", "per_vehicle": "index_counts"}
    min_stops: int = 4  # two requests
    per_vehicle: tuple[tuple[int, int], ...] = ()  # (vehicle, stops)
