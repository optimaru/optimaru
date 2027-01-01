from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class FirstInFirstOutCost(EnterpriseConstraint):
    """Enterprise: dropoffs out of pickup order. Default: hard, weight 1."""

    name = "first_in_first_out_cost"
    label_en = "First in, first out"
    label_ko = "선입선출 하차"
    description_en = (
        "Dropoffs whose load is not the earliest one loaded among those still on board, so that loads leave "
        "a vehicle in the order they came on (a conveyor or a front-to-back bay). One unit of cost is one "
        "such dropoff; 0 means every load comes off in loading order."
    )
    description_ko = (
        "아직 실려 있는 짐 가운데 가장 먼저 실은 것이 아닌 짐을 내리는 하차의 수입니다. 실은 순서대로 내려야 하는 "
        "차량(컨베이어식, 앞에서 뒤로 채우는 적재함)에 씁니다. 그런 하차 하나가 비용 1이며, 0이면 모든 짐을 실은 "
        "순서대로 내립니다."
    )
    default_level = "hard"
