from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Consumers on another facility than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` takes a solved `FacilityLocationProblemModel` (or its dict) with the
    same facilities in the same order, matched by consumer id. A unit is a facility: the consumers that left it.
    The other soft costs are meters and setup costs, so give it a weight in those units (what keeping one
    consumer is worth) or the hard level.
    """

    description_en = (
        "Consumers assigned to another facility than in the reference plan, or now unassigned, counted at the "
        "facility they left. Consumers the reference does not assign never count; 0 means every consumer keeps "
        "its reference facility."
    )
    description_ko = (
        "기준 계획과 다른 시설에 배정되었거나 미배정으로 남은 고객의 수입니다. 기준 계획의 시설별로 집계합니다. 기준 "
        "계획에서 배정되지 않은 고객은 세지 않으며, 0이면 모든 고객이 기준 계획의 시설을 그대로 유지합니다."
    )
