from ..._constraint import Constraint


class AuxiliaryResourceUnavailabilityCost(Constraint):
    """Use of an auxiliary resource inside its unavailable windows. Default: hard, weight 1."""

    name = "auxiliary_resource_unavailability_cost"
    label_en = "Auxiliary resource unavailability"
    label_ko = "보조 자원 사용 불가 시간"
    description_en = (
        "The time operations use an auxiliary resource inside its unavailable windows. One unit is one "
        "time unit of use while unavailable; 0 means no resource is used while it is unavailable."
    )
    description_ko = (
        "공정이 보조 자원의 사용 불가 시간대 안에서 그 자원을 쓴 시간을 더합니다. "
        "사용 불가 중 사용 시간 1단위가 비용 1이며, 0이면 사용 불가 시간대에 쓰인 자원이 없습니다."
    )
