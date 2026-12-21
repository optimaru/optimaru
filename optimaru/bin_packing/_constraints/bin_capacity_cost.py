from ..._constraint import Constraint


class BinCapacityCost(Constraint):
    """Load above the bin capacity, per bin. Default: hard, weight 1."""

    name = "bin_capacity_cost"
    label_en = "Bin capacity"
    label_ko = "상자 용량"
    description_en = (
        "The weight packed into a bin beyond its capacity, summed over the bins. "
        "One unit of cost is one unit of weight over capacity; 0 means every bin is within its capacity."
    )
    description_ko = (
        "상자마다 담긴 무게 가운데 용량을 넘는 양을 모두 더합니다. "
        "초과 무게 1단위가 비용 1이며, 0이면 어느 상자도 용량을 넘지 않습니다."
    )
