from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class PreferredEmployeeCost(EnterpriseConstraint):
    """Enterprise: tasks not done by their preferred employee. Default: soft, weight 1."""

    name = "preferred_employee_cost"
    label_en = "Preferred employee"
    label_ko = "선호 담당자"
    description_en = (
        "Tasks done by someone other than an employee listed for them in preferred, such as the technician "
        "who knows the site. One unit of cost is one such task; 0 means every listed task goes to a preferred "
        "employee."
    )
    description_ko = (
        "preferred에 지정된 직원(예: 현장을 잘 아는 기사)이 아닌 사람이 맡은 작업의 수입니다. 그런 작업 하나가 비용 "
        "1이며, 0이면 지정한 작업이 모두 선호 담당자에게 배정됩니다."
    )
    kinds = {"preferred": "index_pairs"}
    preferred: tuple[tuple[int, int], ...] = ()  # (task, employee); a task may list several
