from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class BinLoadBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of weight across the used bins. Default: soft, weight 1."""

    name = "bin_load_balance_cost"
    label_en = "Even bin loads"
    label_ko = "상자 적재 균형"
    description_en = (
        "The gap between the heaviest and the lightest used bin, so that the load is shared evenly (pallets, "
        "trucks, machines). One unit of cost is one unit of weight; 0 means every used bin carries as much."
    )
    description_ko = (
        "사용한 상자 가운데 가장 무거운 것과 가장 가벼운 것의 무게 차이입니다. 팔레트, 트럭, 설비에 짐을 고르게 나눌 "
        "때 씁니다. 무게 1이 비용 1이며, 0이면 사용한 상자의 무게가 모두 같습니다."
    )
