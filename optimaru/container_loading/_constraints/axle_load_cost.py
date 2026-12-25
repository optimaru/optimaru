from ..._constraint import Constraint


class AxleLoadCost(Constraint):
    """Axle groups loaded above their `max_load`. Default: hard, weight 1.

    For a container with two `axle_groups`, the load on each follows from the lever rule: a
    placed item of weight w whose middle is at x puts w (rear - x) / (rear - front) on the
    front group, the rest on the rear, plus each group's `empty_load` or share of
    `tare_weight`. Checked at departure and after each stop's items are unloaded; the worst
    stage counts, each group's excess rounded up to a whole weight unit and the two added."""

    name = "axle_load_cost"
    label_en = "Axle loads"
    label_ko = "축중"
    description_en = (
        "For each container with axle groups, the load each group carries above its max_load, "
        "by the lever rule over the placed items (plus the empty loads or the tare), at the worst "
        "stage of the route: at departure or after a stop's items are unloaded. One unit of cost "
        "is one weight unit over a limit; 0 means no axle group is overloaded at any stage."
    )
    description_ko = (
        "축 그룹이 있는 컨테이너마다, 각 축 그룹이 받는 하중이 max_load를 넘는 만큼을 더합니다. 하중은 놓인 물품의 "
        "무게(와 공차 하중 또는 tare)에 지렛대 법칙을 적용해 구합니다. 출발 시점과 각 정차지에서 물품을 내린 뒤 "
        "가운데 초과가 가장 큰 단계를 기준으로 합니다. 한도를 넘은 중량 1단위가 비용 1이며, 0이면 어떤 단계에서도 "
        "축이 과적되지 않았습니다."
    )
