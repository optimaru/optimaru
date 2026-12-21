from ..._constraint import Constraint


class DepartmentMinAgeCost(Constraint):
    """Nights a patient below the department minimum age spends there. Default: hard, weight 100."""

    name = "department_min_age_cost"
    label_en = "Below the department's minimum age"
    label_ko = "진료과 최소 연령 미달"
    description_en = (
        "The nights patients younger than their department's minimum age spend there "
        "(a department without a minimum age never counts). "
        "One unit of cost is one such night; 0 means every patient is old enough for their department."
    )
    description_ko = (
        "진료과의 최소 연령보다 어린 환자가 그 진료과에서 지내는 밤을 모두 더합니다. "
        "최소 연령이 없는 진료과는 세지 않습니다. "
        "비용은 그런 밤 1박당 1이며, 0이면 모든 환자가 진료과의 최소 연령을 충족합니다."
    )
