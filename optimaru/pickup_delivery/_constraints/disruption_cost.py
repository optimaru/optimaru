from ..._constraint import ListDisruption


class DisruptionCost(ListDisruption):
    """Stops on another vehicle than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a `PdpSolution` (or its dict), matched by vehicle
    and stop id: per vehicle, the stops (pickups and dropoffs) its reference route held that left it (to
    another vehicle, or unassigned). ``predecessor_weight`` adds that much per stop whose predecessor on its
    route changed (0.0 by default)."""

    description_en = (
        "Stops (pickups and dropoffs) routed on another vehicle than in the reference plan, or left unassigned, "
        "counted at the vehicle they left; with predecessor_weight, also that much per stop whose predecessor "
        "(the stop before it, or the depot) changed. Stops the reference does not route never count; 0 means "
        "every route keeps its reference stops."
    )
    description_ko = (
        "기준 계획과 다른 차량에 배정되었거나 미배정으로 남은 정차지(픽업과 하차)의 수로, 정차지가 떠난 "
        "차량에서 셉니다. predecessor_weight를 주면 바로 앞 정차지(또는 출발 차고지)가 바뀐 정차지마다 "
        "그만큼 더합니다. 기준 계획에서 경로에 없던 정차지는 세지 않으며, 0이면 모든 경로가 기준 계획의 "
        "정차지를 그대로 유지합니다."
    )
