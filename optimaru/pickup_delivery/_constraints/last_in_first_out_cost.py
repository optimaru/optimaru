from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class LastInFirstOutCost(EnterpriseConstraint):
    """Enterprise: dropoffs whose load is not on top. Default: hard, weight 1."""

    name = "last_in_first_out_cost"
    label_en = "Last in, first out"
    label_ko = "후입선출 적재"
    description_en = (
        "Dropoffs whose load is not the last one loaded among those still on board, so that a rear-loaded "
        "vehicle never has to move other loads to reach it. One unit of cost is one such dropoff; 0 means "
        "every load comes off in reverse loading order."
    )
    description_ko = (
        "내리는 짐이 차에 남은 짐 가운데 마지막에 실은 것이 아닌 하차의 수입니다. 뒤에서 싣는 차량이 다른 짐을 옮기지 "
        "않고 꺼낼 수 있게 합니다. 그런 하차 하나가 비용 1이며, 0이면 모든 짐을 실은 순서의 반대로 내립니다."
    )
    default_level = "hard"
