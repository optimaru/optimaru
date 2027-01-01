from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxVehiclesUsedCost(EnterpriseConstraint):
    """Enterprise: more vehicles on the road than allowed. Default: hard, weight 1."""

    name = "max_vehicles_used_cost"
    label_en = "Vehicles in use"
    label_ko = "운행 차량 수 한도"
    description_en = (
        "Vehicles that serve at least one visit beyond value, counted over the listed vehicles (vehicles; not "
        "set = every vehicle), such as only three of the hired trucks at once. One unit of cost is one vehicle "
        "too many; 0 means at most value of the counted vehicles go out."
    )
    description_ko = (
        "방문을 하나라도 맡은 차량 수가 value를 넘는 만큼입니다. vehicles에 지정한 차량만 계산하며, 정하지 않으면 모든 "
        "차량이 대상입니다. 예를 들어 용차를 세 대까지만 쓸 때 사용합니다. 초과한 차량 한 대가 비용 1이며, 0이면 대상 "
        "차량 가운데 value대 이하만 운행합니다."
    )
    kinds = {"value": "count", "vehicles": "indices"}
    default_level = "hard"
    value: int = 1
    vehicles: tuple[int, ...] | None = None
