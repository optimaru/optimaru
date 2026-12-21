from ..._constraint import Constraint


class DepartmentSpecialtyCost(Constraint):
    """Nights spent in a department that does not offer the specialty at all. Default: soft, weight 10."""

    name = "department_specialty_cost"
    label_en = "Department specialty"
    label_ko = "진료과 전문 분야 불일치"
    description_en = (
        "The nights stays spend in a department that does not offer their specialty. "
        "One unit of cost is one such night; 0 means every stay is in a department offering its specialty."
    )
    description_ko = (
        "입원 환자에게 필요한 전문 분야를 다루지 않는 진료과에서 지내는 밤을 모두 더합니다. "
        "비용은 그런 밤 1박당 1이며, "
        "0이면 모든 입원 환자가 자신에게 필요한 전문 분야를 다루는 진료과에 있습니다."
    )
