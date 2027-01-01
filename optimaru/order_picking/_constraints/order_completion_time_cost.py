from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class OrderCompletionTimeCost(EnterpriseConstraint):
    """Enterprise: the time until each order is complete, summed. Default: soft, weight 1."""

    name = "order_completion_time_cost"
    label_en = "Order turnaround"
    label_ko = "주문 완료 시간"
    description_en = (
        "The seconds until each order is complete, summed over the orders (orders lists them; left unset, "
        "every order). An order is complete when the last of the trolleys that pick for it is back at its "
        "parking spot; a tour takes its path length divided by speed (distance per second) plus "
        "handling_seconds per pick task. An order with no pick on any trolley is never counted. One unit of "
        "cost is one second of one order; lower means orders are ready sooner."
    )
    description_ko = (
        "주문이 끝나기까지 걸린 시간(초)을 주문마다 더합니다(orders에 지정한 주문, 비워 두면 모든 주문). 주문은 그 "
        "주문을 피킹한 트롤리 가운데 마지막 것이 주차 위치로 돌아왔을 때 끝나며, 순회 시간은 경로 길이를 speed(초당 "
        "거리)로 나눈 값에 피킹 작업마다 handling_seconds를 더한 것입니다. 어느 트롤리도 피킹하지 않은 주문은 "
        "제외합니다. 주문 하나의 1초가 비용 1이며, 낮을수록 주문이 일찍 준비됩니다."
    )
    kinds = {"orders": "indices", "speed": "positive", "handling_seconds": "amount"}
    orders: tuple[int, ...] | None = None  # positions in the orders; None = every order
    speed: float = 1.0  # distance units per second
    handling_seconds: float = 0.0  # per pick task
