from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class MaxTasksPerEmployeeCost(EnterpriseConstraint):
    """Enterprise: tasks beyond `value` for one employee. Default: hard, weight 1."""

    name = "max_tasks_per_employee_cost"
    label_en = "Tasks per employee"
    label_ko = "직원당 작업 수"
    description_en = (
        "Tasks an employee holds beyond value. One unit of cost is one task too many; 0 means nobody holds "
        "more than value tasks."
    )
    description_ko = (
        "직원이 value를 넘겨 맡은 작업 수입니다. 초과한 작업 하나가 비용 1이며, 0이면 아무도 value개보다 많은 작업을 "
        "맡지 않습니다."
    )
    kinds = {"value": "count"}
    default_level = "hard"
    value: int = 8
