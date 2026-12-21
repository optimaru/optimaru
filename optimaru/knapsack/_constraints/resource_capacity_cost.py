from ..._constraint import Constraint


class ResourceCapacityCost(Constraint):
    """Selected usage above each declared resource capacity. Default: hard, weight 1."""

    name = "resource_capacity_cost"
    label_en = "Resource capacity"
    label_ko = "자원 용량"
    description_en = (
        "Usage of each declared resource beyond its capacity, summed over the resources; usage of a resource "
        "without a capacity is ignored. One unit of cost is one unit of a resource over its capacity; "
        "0 means every resource fits."
    )
    description_ko = (
        "용량이 정해진 자원마다 선택한 물품의 사용량이 용량을 넘는 양을 모두 더하며, 용량이 없는 자원의 사용량은 "
        "무시합니다. 초과 사용량 1단위가 비용 1이며, 0이면 모든 자원의 사용량이 용량 안에 있습니다."
    )
