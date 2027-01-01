from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class ForbiddenEmployeeCost(EnterpriseConstraint):
    """Enterprise: tasks done by an employee who must not do them. Default: hard, weight 1."""

    name = "forbidden_employee_cost"
    label_en = "Excluded employee"
    label_ko = "배정 금지 담당자"
    description_en = (
        "Tasks done by an employee listed against them in forbidden, such as a customer who asked not to see "
        "someone again. One unit of cost is one such task; 0 means no task goes to an excluded employee."
    )
    description_ko = (
        "forbidden에 지정된 직원(예: 고객이 다시 만나고 싶지 않다고 한 직원)이 맡은 작업의 수입니다. 그런 작업 하나가 "
        "비용 1이며, 0이면 금지된 직원에게 배정된 작업이 없습니다."
    )
    kinds = {"forbidden": "index_pairs"}
    default_level = "hard"
    forbidden: tuple[tuple[int, int], ...] = ()  # (task, employee)
