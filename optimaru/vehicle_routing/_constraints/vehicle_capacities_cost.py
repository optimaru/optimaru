from ..._constraint import Constraint


class VehicleCapacitiesCost(Constraint):
    """Demand loaded beyond the vehicle's extra capacity dimensions. Default: hard, weight 1.

    ``Vehicle.capacities`` against ``Visit.demands`` (weight, volume, ...), beside the one
    dimension of `VehicleCapacityCost`. Evaluates only the vehicles that list capacities.
    Engine-only (no CP-SAT plugin)."""

    name = "vehicle_capacities_cost"
    label_en = "Vehicle capacities"
    label_ko = "차량 추가 용량"
    description_en = (
        "For each extra capacity dimension of a vehicle (weight, volume, ...), the summed demand "
        "of its visits above that capacity (the most carried at any one point when some load is "
        "picked up on the route), added over the dimensions. One unit of cost is one unit of "
        "demand over a capacity; 0 means no vehicle is overloaded in any dimension."
    )
    description_ko = (
        "차량의 추가 용량 차원(무게, 부피 등)마다 차량이 맡은 방문지의 수요 합(경로 중에 싣는 짐이 "
        "있으면 한 시점에 가장 많이 실은 양)이 그 용량을 넘는 만큼을 모든 차원에 걸쳐 더합니다. 용량을 "
        "넘은 수요 1단위가 비용 1이며, 0이면 어떤 차량도 어느 차원에서도 용량을 넘지 않습니다."
    )
