from ..._constraint import Constraint


class AuxiliaryResourceCapacityCost(Constraint):
    """Concurrent use above an auxiliary resource's capacity. Default: hard, weight 1."""

    name = "auxiliary_resource_capacity_cost"
    label_en = "Auxiliary resource capacity"
    label_ko = "보조 자원 용량"
    description_en = (
        "For every operator, reticle, fixture or transporter, the time during which more operations use it "
        "than its capacity, weighted by the excess (an operation listing a resource twice uses it twice). "
        "One unit is one use-time unit above capacity; 0 means no resource is over-used."
    )
    description_ko = (
        "작업자·레티클·지그·반송기마다 용량보다 많은 공정이 쓰는 시간에 초과 사용 수를 곱해 더합니다(한 공정이 같은 "
        "자원을 두 번 지정하면 두 번 쓰는 것으로 계산합니다). 사용 하나가 시간 1단위만큼 용량을 넘으면 비용 1이며, "
        "0이면 용량을 넘겨 쓰인 자원이 없습니다."
    )
