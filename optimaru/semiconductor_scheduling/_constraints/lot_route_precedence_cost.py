from ..._constraint import Constraint


class LotRoutePrecedenceCost(Constraint):
    """Route steps that start before their release or their previous step's end. Default: hard, weight 1."""

    name = "lot_route_precedence_cost"
    label_en = "Lot route precedence"
    label_ko = "로트 공정 순서"
    description_en = (
        "The time a lot's first step starts before the lot's release, plus the time each route step "
        "starts before the previous step ends. One unit is one time unit too early; 0 means every lot "
        "starts after its release and follows its route in order."
    )
    description_ko = (
        "첫 공정이 로트 투입 시각보다 일찍 시작한 시간과, 각 공정이 앞 공정이 끝나기 전에 시작한 시간을 더합니다. "
        "앞당겨진 시간 1단위가 비용 1이며, 0이면 모든 로트가 투입 후 공정 순서대로 진행됩니다."
    )
