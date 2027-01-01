from ..._constraint import Constraint


class MachineEligibilityCost(Constraint):
    """Operations without an assignment on an eligible machine. Default: hard, weight 1."""

    name = "machine_eligibility_cost"
    label_en = "Eligible equipment"
    label_ko = "적격 설비"
    description_en = (
        "Counts every operation that has no assignment, runs on a machine none of its options names, "
        "or runs longer or shorter than that option's duration. One unit is one such operation; "
        "0 means every operation runs on an eligible tool for exactly its duration."
    )
    description_ko = (
        "배정되지 않았거나, 어느 선택지에도 없는 설비에서 처리되거나, 처리 시간이 선택지의 처리 시간과 다른 공정의 "
        "수입니다. 해당 공정마다 비용 1을 더하며, 0이면 모든 공정이 적격 설비에서 정해진 처리 시간 동안 처리됩니다."
    )
