from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class CrewWorkloadBalanceCost(EnterpriseConstraint):
    """Enterprise: the spread of job days across crews. Default: soft, weight 1."""

    name = "crew_workload_balance_cost"
    label_en = "Crew workload balance"
    label_ko = "작업조 업무량 균형"
    description_en = (
        "The gap between the crew with the most job days and the one with the fewest. One unit of cost is one "
        "day; 0 means every crew works as many days."
    )
    description_ko = "작업 일수가 가장 많은 작업조와 가장 적은 작업조의 차이입니다. 하루가 비용 1이며, 0이면 모든 작업조가 같은 일수를 일합니다."
