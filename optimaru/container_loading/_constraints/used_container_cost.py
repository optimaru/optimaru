from ..._constraint import Constraint


class UsedContainerCost(Constraint):
    """Cost of the containers in use. Default: soft, weight 1.

    A container is in use when it holds a placed item; it then costs its `cost` (1 by
    default, so the total is the number of containers used)."""

    name = "used_container_cost"
    label_en = "Containers used"
    label_ko = "사용한 컨테이너"
    description_en = (
        "The sum of the cost of every container that holds a placed item. With every cost at "
        "1 this is the number of containers used; with a cost per carton or vehicle type it is "
        "the price of the ones chosen. 0 only when nothing is placed."
    )
    description_ko = (
        "물품이 하나라도 놓인 컨테이너의 cost를 모두 더합니다. cost가 전부 1이면 사용한 컨테이너 "
        "수이고, 상자나 차량 종류별로 cost를 주면 선택한 것들의 가격입니다. 놓인 물품이 없을 "
        "때만 0입니다."
    )
