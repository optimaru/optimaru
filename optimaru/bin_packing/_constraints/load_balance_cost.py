from ..._constraint import Constraint


class LoadBalanceCost(Constraint):
    """Load a bin in use is short of the even share, per bin. Opt-in: soft, weight 0."""

    name = "load_balance_cost"
    label_en = "Load balance"
    label_ko = "상자 무게 균형"
    description_en = (
        "For each bin in use: how far its load is below the even share, the total item weight divided by "
        "the fewest bins that could hold it. 0 means every bin in use carries at least its share."
    )
    description_ko = (
        "사용한 상자마다 담긴 무게가 균등 몫에 못 미치는 양을 더합니다. 균등 몫은 전체 물건 무게를 "
        "그 무게를 담을 수 있는 최소 상자 수로 나눈 값입니다. 0이면 사용한 상자가 모두 균등 몫 이상을 담고 있습니다."
    )
