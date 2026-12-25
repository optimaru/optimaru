from ..._constraint import ListDisruption


class DisruptionCost(ListDisruption):
    """Pick tasks on another trolley than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` an `OrderPickingResponse` (or its dict), matched by
    trolley and pick task id: per trolley, the pick tasks its reference route held that left it (to another
    trolley, or unassigned). ``predecessor_weight`` adds that much per pick task whose predecessor on its
    route changed (0.0 by default)."""

    description_en = (
        "Pick tasks on another trolley than in the reference plan, or left unassigned, counted at the trolley "
        "they left; with predecessor_weight, also that much per pick task whose predecessor (the pick before it, "
        "or the start of the round) changed. Pick tasks the reference does not route never count; 0 means every "
        "trolley keeps its reference pick tasks."
    )
    description_ko = (
        "기준 계획과 다른 트롤리에 배정되었거나 미배정으로 남은 피킹 작업의 수입니다. 기준 계획의 트롤리별로 "
        "집계합니다. predecessor_weight를 주면 바로 앞 피킹(또는 라운드 시작)이 바뀐 피킹 작업마다 그만큼 더합니다. "
        "기준 계획에서 경로에 없던 피킹 작업은 세지 않으며, 0이면 모든 트롤리가 기준 계획의 피킹 작업을 그대로 "
        "유지합니다."
    )
