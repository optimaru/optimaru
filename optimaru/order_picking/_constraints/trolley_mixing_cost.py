from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TrolleyMixingCost(EnterpriseConstraint):
    """Enterprise: orders of too many different kinds on one trolley. Default: hard, weight 1."""

    name = "trolley_mixing_cost"
    label_en = "No mixing on a trolley"
    label_ko = "트롤리 혼적 제한"
    description_en = (
        "Distinct labels among the orders a trolley picks for, beyond max_distinct. order_labels gives each "
        "order one label, such as its carrier, its route or its shipping date; an order without a label is "
        "never counted. One unit of cost is one label too many on one trolley; 0 means no trolley mixes more "
        "than max_distinct kinds of order."
    )
    description_ko = (
        "트롤리가 맡은 주문들의 서로 다른 라벨 수가 max_distinct를 넘긴 만큼입니다. order_labels에 주문마다 라벨 "
        "하나(운송사, 노선, 출고일 등)를 지정하며, 라벨이 없는 주문은 제외합니다. 한 트롤리에서 초과한 라벨 "
        "하나가 비용 1이며, 0이면 어느 트롤리도 max_distinct가지보다 많은 종류의 주문을 섞지 않습니다."
    )
    kinds = {"order_labels": "index_labels", "max_distinct": "count"}
    default_level = "hard"
    order_labels: tuple[tuple[int, str], ...] = ()  # (order, label)
    max_distinct: int = 1
