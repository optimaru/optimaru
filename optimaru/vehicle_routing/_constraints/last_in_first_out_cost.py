from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class LastInFirstOutCost(EnterpriseConstraint):
    """Enterprise: loads that are not on top when they are unloaded. Default: hard, weight 1."""

    name = "last_in_first_out_cost"
    label_en = "Last in, first out"
    label_ko = "후입선출 적재"
    description_en = (
        "Visits whose load, picked up at an earlier visit of their group (picked_up_at), is not the last load "
        "still on board when it is delivered, so that a rear-loaded vehicle never has to move other loads to "
        "reach it. One unit of cost is one such delivery; 0 means every load comes off in reverse loading order."
    )
    description_ko = (
        "같은 그룹의 앞선 방문(picked_up_at)에서 실은 짐을 내릴 때, 그 짐이 차에 남은 짐 가운데 마지막에 실은 것이 "
        "아닌 방문의 수입니다. 뒤에서 싣는 차량이 다른 짐을 옮기지 않고 꺼낼 수 있게 합니다. 그런 하차 하나가 비용 "
        "1이며, 0이면 모든 짐을 실은 순서의 반대로 내립니다."
    )
    default_level = "hard"
