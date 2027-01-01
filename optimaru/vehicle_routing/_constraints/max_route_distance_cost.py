from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxRouteDistanceCost(EnterpriseConstraint):
    """Enterprise: driving distance beyond a per-vehicle limit. Default: hard, weight 1."""

    name = "max_route_distance_cost"
    label_en = "Maximum route distance"
    label_ko = "최대 경로 거리"
    description_en = (
        "Meters a vehicle drives beyond its distance limit: max_meters for every vehicle, or a limit of its "
        "own in per_vehicle. One unit of cost is one meter over the limit; 0 means every route is within it."
    )
    description_ko = (
        "차량이 거리 한도를 넘겨 달린 거리(미터)입니다. 한도는 모든 차량에 같은 max_meters이거나 per_vehicle에 "
        "지정한 차량별 값입니다. 초과한 1미터가 비용 1이며, 0이면 모든 경로가 한도 안에 있습니다."
    )
    kinds = {"max_meters": "amount", "per_vehicle": "index_numbers"}
    default_level = "hard"
    max_meters: float | None = None  # None = no limit for the vehicles per_vehicle leaves out
    per_vehicle: tuple[tuple[int, float], ...] = ()  # (vehicle, meters)
