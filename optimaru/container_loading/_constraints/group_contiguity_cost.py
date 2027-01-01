from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class GroupContiguityCost(EnterpriseConstraint):
    """Enterprise: a group's items standing apart in a container. Default: soft, weight 1."""

    name = "group_contiguity_cost"
    label_en = "Groups loaded together"
    label_ko = "그룹 붙여 싣기"
    description_en = (
        "Per container and group (an item's group), the separate clusters of the group's placed items beyond "
        "one. Two items are in one cluster when they touch, face to face with a positive contact area, "
        "directly or through other items of the group, so that an order or a store aisle comes off the truck "
        "in one piece. One unit of cost is one extra cluster; 0 means every group stands together."
    )
    description_ko = (
        "컨테이너와 그룹(물품의 group)마다, 컨테이너에 놓인 그 그룹의 물품들이 서로 떨어진 덩어리로 나뉜 수에서 1을 "
        "뺀 값입니다. 두 물품이 면끼리 닿으면(닿는 면적이 0보다 크면, 같은 그룹의 다른 물품을 거쳐도 됩니다) 한 "
        "덩어리입니다. 주문이나 매장 통로 단위의 짐을 한곳에 모아 내리게 합니다. 덩어리 하나가 더 생길 때마다 비용 "
        "1이며, 0이면 모든 그룹이 붙어 있습니다."
    )
