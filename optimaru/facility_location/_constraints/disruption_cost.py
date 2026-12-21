from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Consumers served by another facility than in a reference plan (minimal-disruption replanning).
    Default: soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `FacilityLocationProblemModel` (or its
    dict), matched by consumer id, on the same facilities in the same order: per facility, the consumers
    it served in the reference that left it. Each consumer costs 1 on the soft level, where the other
    soft costs are meters and setup costs: give it a weight in those units (what keeping one consumer is
    worth), or the hard level."""

    description_en = (
        "Consumers assigned to another facility than in the reference plan, or now unassigned, counted at the "
        "facility they left. Consumers the reference does not assign never count; 0 means every consumer keeps "
        "its reference facility."
    )
    description_ko = (
        "기준 계획과 다른 시설에 배정되었거나 이제 배정되지 않은 고객의 수로, 고객이 떠난 시설에서 "
        "셉니다. 기준 계획에서 배정되지 않은 고객은 세지 않으며, 0이면 모든 고객이 기준 계획의 시설을 "
        "그대로 유지합니다."
    )
