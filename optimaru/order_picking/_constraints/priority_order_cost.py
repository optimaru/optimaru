from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class PriorityOrderCost(EnterpriseConstraint):
    """Enterprise: how far a trolley travels before it finishes a priority order. Default: soft, weight 1."""

    name = "priority_order_cost"
    label_en = "Priority orders first"
    label_ko = "우선 주문 먼저"
    description_en = (
        "For every order in priorities, the distance its trolley travels from the start of its path to the "
        "order's last pick, times the order's priority, so that urgent orders are completed early in a wave. "
        "One unit of cost is one weighted unit of distance; 0 means no priority order is listed."
    )
    description_ko = (
        "priorities에 지정한 주문마다, 트롤리가 경로 시작부터 그 주문의 마지막 피킹까지 이동한 거리에 우선순위를 "
        "곱합니다. 급한 주문을 웨이브 앞쪽에서 끝내게 합니다. 우선순위를 곱한 거리 1이 비용 1이며, 지정한 주문이 "
        "없으면 0입니다."
    )
    kinds = {"priorities": "index_numbers"}
    priorities: tuple[tuple[int, float], ...] = ()  # (order, priority): positions in the orders
