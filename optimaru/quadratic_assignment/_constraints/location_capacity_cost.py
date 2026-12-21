from ..._constraint import Constraint


class LocationCapacityCost(Constraint):
    """Facility demand above a location's capacity. Default: hard, weight 1."""

    name = "location_capacity_cost"
    label_en = "Location capacity"
    label_ko = "위치 용량"
    description_en = (
        "Demand of the facility at each location beyond the location's capacity, summed over the locations "
        "with a capacity; a facility without a facility_demands entry has demand 0. One unit of cost is one "
        "unit of demand over capacity; 0 means every location is within its capacity."
    )
    description_ko = (
        "용량이 정해진 위치마다 그 위치에 놓인 시설의 수요가 용량을 넘는 만큼을 모두 더한 값이며, "
        "facility_demands에 없는 시설의 수요는 0으로 봅니다. 초과 수요 1단위가 비용 1이며, 0이면 모든 위치가 "
        "용량을 넘지 않습니다."
    )
