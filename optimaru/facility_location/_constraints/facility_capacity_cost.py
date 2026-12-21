from ..._constraint import Constraint


class FacilityCapacityCost(Constraint):
    """Demand above capacity at a facility in use. Default: hard, weight 1."""

    name = "facility_capacity_cost"
    label_en = "Facility capacity"
    label_ko = "시설 용량"
    description_en = (
        "Demand assigned to a facility beyond its capacity, summed over the facilities in use. "
        "One unit of cost is one unit of demand over capacity; 0 means every facility is within its capacity."
    )
    description_ko = (
        "사용 중인 시설마다 배정된 수요 가운데 용량을 넘는 양을 모두 더합니다. "
        "초과 수요 1단위가 비용 1이며, 0이면 모든 시설이 용량 안에 있습니다."
    )
