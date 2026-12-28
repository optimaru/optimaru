from ..._constraint import Constraint


class ConfrontationCountImbalanceCost(Constraint):
    """How unevenly the meetings are spread over the pairs of teams (load-balance unfairness), as one total.
    Default: soft, weight 1.

    Two slots of different teams on one day are one meeting. Pairs that never meet are left out.
    """

    name = "confrontation_count_imbalance_cost"
    label_en = "Uneven head-to-head counts across team pairs"
    label_ko = "팀 쌍별 맞대결 수 불균형"
    description_en = (
        "How unevenly the head-to-head meetings are spread over the team pairs that meet: "
        "sqrt(sum(count^2) - sum(count)^2 / n) over the n pairs with at least one same-day meeting, "
        "rounded to 6 significant figures. One unit of cost is one unit of that spread; 0 means every "
        "meeting pair meets equally often."
    )
    description_ko = (
        "맞붙는 팀 쌍들 사이에 맞대결이 얼마나 고르지 않게 나뉘었는지 나타냅니다. 같은 날 한 번 이상 만나는 n개 팀 "
        "쌍의 맞대결 수로 sqrt(제곱합 - 합의 제곱 / n)을 유효숫자 6자리로 계산합니다. 이 값이 그대로 비용이며, 0이면 "
        "맞붙는 모든 팀 쌍이 같은 횟수만큼 만납니다."
    )
