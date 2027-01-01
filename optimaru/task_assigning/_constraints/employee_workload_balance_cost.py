from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class EmployeeWorkloadBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of working time across employees. Default: soft, weight 1."""

    name = "employee_workload_balance_cost"
    label_en = "Workload balance"
    label_ko = "업무량 균형"
    description_en = (
        "The gap between the employee with the most task minutes and the one with the fewest. One unit of cost "
        "is one minute; 0 means everyone works as long."
    )
    description_ko = (
        "작업 시간이 가장 많은 직원과 가장 적은 직원의 차이(분)입니다. 1분이 비용 1이며, 0이면 모든 직원의 작업 "
        "시간이 같습니다."
    )
