from ..._constraint import Constraint


class VehicleCapacityCost(Constraint):
    """Demand loaded beyond what the vehicle can carry. Default: hard, weight 1."""

    name = "vehicle_capacity_cost"
    label_en = "Vehicle capacity"
    label_ko = "차량 용량"
    description_en = (
        "The summed demand of a vehicle's visits above its capacity; when some load is picked up "
        "on the route (`picked_up_at`), the most the vehicle carries at any one point instead. One "
        "unit of cost is one unit of demand over capacity; 0 means no vehicle is overloaded."
    )
    description_ko = (
        "차량이 맡은 방문지의 수요 합이 차량 용량을 넘는 만큼을 더합니다. 경로 중에 싣는 짐이 있으면"
        "(`picked_up_at`) 수요 합 대신 경로 중 한 시점에 가장 많이 실은 양을 봅니다. 용량을 넘은 수요 "
        "1단위가 비용 1이며, 0이면 어떤 차량도 용량을 넘지 않습니다."
    )
