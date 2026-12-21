from ..._constraint import ListDisruption


class DisruptionCost(ListDisruption):
    """Visits on another vehicle than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a `RouteSolution` (or its dict), matched by
    vehicle and visit id: per vehicle, the visits its reference route held that left it (to another
    vehicle, or unassigned). ``predecessor_weight`` adds that much per visit whose predecessor on its
    route changed (0.0 by default)."""

    description_en = (
        "Visits routed on another vehicle than in the reference plan, or left unassigned, counted at the vehicle "
        "they left; with predecessor_weight, also that much per visit whose predecessor (the visit before it, or "
        "the depot) changed. Visits the reference does not route never count; 0 means every route keeps its "
        "reference visits."
    )
    description_ko = (
        "기준 계획과 다른 차량에 배정되었거나 미배정으로 남은 방문지의 수로, 방문지가 떠난 차량에서 "
        "셉니다. predecessor_weight를 주면 바로 앞 방문지(또는 출발지)가 바뀐 방문지마다 "
        "그만큼 더합니다. 기준 계획에서 경로에 없던 방문지는 세지 않으며, 0이면 모든 경로가 기준 "
        "계획의 방문지를 그대로 유지합니다."
    )
