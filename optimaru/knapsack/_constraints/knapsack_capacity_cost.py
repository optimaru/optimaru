from ..._constraint import Constraint


class KnapsackCapacityCost(Constraint):
    """Selected weight above the knapsack capacity. Default: hard, weight 1."""

    name = "knapsack_capacity_cost"
    label_en = "Knapsack capacity"
    label_ko = "배낭 용량"
    description_en = (
        "Total weight of the selected items beyond the knapsack's capacity. "
        "One unit of cost is one unit of weight over capacity; 0 means the selection fits."
    )
    description_ko = (
        "선택한 물품의 무게 합이 배낭 용량을 넘는 양입니다. "
        "초과 무게 1단위가 비용 1이며, 0이면 선택한 물품이 용량 안에 들어갑니다."
    )
