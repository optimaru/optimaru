from ..._constraint import Constraint


class DepartmentMaxAgeCost(Constraint):
    """Nights a patient above the department maximum age spends there. Default: hard, weight 100."""

    name = "department_max_age_cost"
    label_en = "Above the department's maximum age"
    label_ko = "진료과 최대 연령 초과"
    description_en = (
        "The nights patients older than their department's maximum age spend there "
        "(a department without a maximum age never counts). "
        "One unit of cost is one such night; 0 means every patient is young enough for their department."
    )
    description_ko = (
        "진료과의 최대 연령보다 나이가 많은 환자가 그 진료과에서 지내는 밤을 모두 더합니다. "
        "최대 연령이 없는 진료과는 세지 않습니다. "
        "비용은 그런 밤 1박당 1이며, 0이면 모든 환자가 진료과의 최대 연령을 넘지 않습니다."
    )
