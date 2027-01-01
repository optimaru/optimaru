from dataclasses import dataclass

from ..._enterprise_constraint import EnterpriseConstraint


@dataclass(frozen=True)
class TaskGroupSplitCost(EnterpriseConstraint):
    """Enterprise: task groups split across employees. Default: soft, weight 1."""

    name = "task_group_split_cost"
    label_en = "Keep task groups together"
    label_ko = "작업 묶음 유지"
    description_en = (
        "For every group in groups (tasks sharing a label, such as the jobs of one site visit), the number of "
        "employees beyond one who work on it. One unit of cost is one extra employee; 0 means every group is "
        "done by one person."
    )
    description_ko = (
        "groups에서 같은 이름을 가진 작업 묶음(예: 한 현장 방문의 작업들)마다 맡은 직원이 한 명을 넘는 수입니다. "
        "추가 직원 한 명이 비용 1이며, 0이면 모든 묶음을 한 사람이 맡습니다."
    )
    kinds = {"groups": "index_labels"}
    groups: tuple[tuple[int, str], ...] = ()  # (task, group)
