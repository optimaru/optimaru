from ..._constraint import Constraint


class DepartmentSpecialtyPriorityCost(Constraint):
    """Nights spent in a department offering the specialty only at priority > 1. Default: soft, weight 10.

    Valued by (priority - 1). A department not offering the specialty at all is already
    valued by `department_specialty_cost`, so this stays silent."""

    name = "department_specialty_priority_cost"
    label_en = "Department specialty priority"
    label_ko = "진료과 전문 분야 우선순위"
    description_en = (
        "For a stay in a department that offers its specialty at priority p > 1: (p - 1) times its nights. "
        "0 means every stay is in a department with its specialty at priority 1 "
        "(a department without the specialty is counted by department_specialty_cost instead)."
    )
    description_ko = (
        "입원 환자가 자신에게 필요한 전문 분야를 우선순위 p > 1로 다루는 진료과에 있으면, "
        "(p - 1)에 재원 밤 수를 곱해 더합니다. "
        "0이면 모든 입원 환자가 자신에게 필요한 전문 분야를 1순위로 다루는 진료과에 있습니다. "
        "그 전문 분야를 아예 다루지 않는 진료과는 여기서 세지 않고 department_specialty_cost가 셉니다."
    )
