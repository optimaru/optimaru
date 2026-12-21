from ..._constraint import Constraint


class SquaredOrderAgeCost(Constraint):
    """Squared seconds from each order to its dropoff finishing. Default: soft, weight 0 (opt-in).

    Only dropoffs count, and each request counts on its own, so one very late
    order costs more than several slightly late ones. An unassigned request is
    charged as if finished an hour into the plan: otherwise leaving out the
    oldest orders would be the cheapest thing to do. It is an order *age*, not
    lateness past a due time. The square is part of the raw cost, so an
    exponent compounds it (exponent 2 gives a 4th power)."""

    name = "squared_order_age_cost"
    label_en = "Squared order age"
    label_ko = "주문 경과 시간 제곱"
    description_en = (
        "For every request, the squared seconds from its `order_time` to the end of its dropoff, so "
        "one very old order costs more than several slightly old ones. An unassigned request is charged "
        "as if its dropoff finished one hour into the plan. One unit of cost is one second squared; 0 "
        "only when every dropoff finishes at its order time. Opt-in: the default weight is 0."
    )
    description_ko = (
        "요청마다 `order_time`부터 하차가 끝날 때까지 걸린 시간(초)의 제곱을 더하므로, 아주 오래 기다린 "
        "주문 하나가 조금씩 기다린 주문 여럿보다 비용이 큽니다. 배정되지 않은 요청은 계획 시작 1시간 뒤에 하차가 끝난 "
        "것으로 계산합니다. 1초의 제곱이 비용 1이며, 모든 하차가 주문 시각에 끝날 때만 0입니다. 기본 "
        "가중치가 0이므로 가중치를 주어야 점수에 반영됩니다."
    )
