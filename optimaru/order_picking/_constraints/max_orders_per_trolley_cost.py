from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxOrdersPerTrolleyCost(EnterpriseConstraint):
    """Enterprise: orders on one trolley beyond `value`. Default: hard, weight 1."""

    name = "max_orders_per_trolley_cost"
    label_en = "Orders per trolley"
    label_ko = "트롤리당 주문 수"
    description_en = (
        "Orders a trolley picks for beyond value, such as the slots of a sorting wall. One unit of cost is one "
        "order too many; 0 means no trolley holds more than value orders."
    )
    description_ko = (
        "트롤리가 value를 넘겨 맡은 주문 수입니다. 분류 선반의 칸 수처럼 주문 수에 한도가 있을 때 씁니다. 초과한 "
        "주문 하나가 비용 1이며, 0이면 어느 트롤리도 value개보다 많은 주문을 맡지 않습니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 8
