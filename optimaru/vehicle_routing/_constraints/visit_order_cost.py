from ..._constraint import Constraint


class VisitOrderCost(Constraint):
    """Visits served before one they have to come after. Default: hard, weight 1000.

    `after` on a visit names visits of its group that are served earlier on the route:
    a partial order on the group. Engine-only (no CP-SAT plugin)."""

    name = "visit_order_cost"
    label_en = "Visit order"
    label_ko = "방문 순서"
    description_en = (
        "Pairs of visits on one route that are served the wrong way round: a visit before one that "
        "its `after` says it follows. One unit of cost is one such pair; 0 means every route keeps "
        "the order. A pair whose visits ride different vehicles is priced by `visit_group_cost`."
    )
    description_ko = (
        "한 경로에서 순서가 뒤바뀐 방문지 쌍을 셉니다. `after`에 지정된 방문지보다 먼저 방문한 경우입니다. 순서를 "
        "어긴 쌍마다 비용 1을 더하며, 0이면 모든 경로가 순서를 지킵니다. 두 방문지가 서로 다른 차량에 배정되면 "
        "`visit_group_cost`에서 비용을 계산합니다."
    )
