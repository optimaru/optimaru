from ..._constraint import Constraint


class VehicleCapacityCost(Constraint):
    """Load accumulated along the route above vehicle capacity. Default: hard, weight 1.

    Goods board at the pickup and leave at the matching dropoff, so what must fit
    is the **peak** in between, not the route total. The excess is charged at
    every node where it persists — exactly like a full recompute."""

    name = "vehicle_capacity_cost"
    label_en = "Vehicle capacity"
    label_ko = "차량 용량"
    description_en = (
        "The running load (up at a pickup, down at its dropoff) above the vehicle's capacity, "
        "charged at every stop where the excess persists. One unit of cost is one unit of demand "
        "over capacity at one stop; 0 means no vehicle is ever overloaded."
    )
    description_ko = (
        "픽업에서 늘고 하차에서 줄어드는 적재량이 차량 용량을 넘으면, 초과가 이어지는 정차지마다 그 "
        "초과량을 더합니다. 한 정차지에서 용량을 넘은 수요 1단위가 비용 1이며, 0이면 어떤 차량도 용량을 넘지 않습니다."
    )
