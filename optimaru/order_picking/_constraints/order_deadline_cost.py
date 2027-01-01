from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class OrderDeadlineCost(EnterpriseConstraint):
    """Enterprise: orders whose trolley is back after the order's due time. Default: soft, weight 1."""

    name = "order_deadline_cost"
    label_en = "Order due times"
    label_ko = "주문 마감 시각"
    description_en = (
        "For every order in due_seconds, the seconds by which it is complete after its due time. An order is "
        "complete when the last of the trolleys that pick for it is back at its parking spot; a trolley "
        "leaves at start_seconds and its tour takes its path length divided by speed (distance per second) "
        "plus handling_seconds per pick task. An order with no pick on any trolley is never counted. One unit "
        "of cost is one second late; 0 means every listed order is complete by its due time."
    )
    description_ko = (
        "due_seconds에 지정한 주문마다 마감 시각보다 늦게 끝난 시간(초)입니다. 주문은 그 주문을 피킹한 트롤리 가운데 "
        "마지막 것이 주차 위치로 돌아왔을 때 끝납니다. 트롤리는 start_seconds에 출발하고, 순회 시간은 경로 길이를 "
        "speed(초당 거리)로 나눈 값에 피킹 작업마다 handling_seconds를 더한 것입니다. 어느 트롤리도 피킹하지 않은 "
        "주문은 제외합니다. 늦은 1초가 비용 1이며, 0이면 지정한 주문이 모두 마감 안에 끝납니다."
    )
    kinds = {
        "due_seconds": "index_numbers",
        "start_seconds": "amount",
        "speed": "positive",
        "handling_seconds": "amount",
    }
    due_seconds: tuple[tuple[int, float], ...] = ()  # (order, due time in seconds)
    start_seconds: float = 0.0  # when every trolley leaves
    speed: float = 1.0  # distance units per second
    handling_seconds: float = 0.0  # per pick task
