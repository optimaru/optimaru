from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Stays in another bed than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `BedPlanModel` (or its dict), matched by
    stay id: per bed, the stays it held in the reference that left it (to another bed, or to "no bed").
    A stay the reference left without a bed (bed_id None) never counts."""

    description_en = (
        "Stays given another bed than in the reference plan, or now left without a bed, counted at the bed they "
        "left. Stays the reference leaves without a bed never count; 0 means every stay keeps its reference bed."
    )
    description_ko = (
        "기준 계획과 다른 병상을 배정받았거나 이제 병상 없이 남은 입원의 수로, 입원이 떠난 병상에서 "
        "셉니다. 기준 계획에서 병상이 없던 입원은 세지 않으며, 0이면 모든 입원이 기준 계획의 병상을 "
        "그대로 유지합니다."
    )
