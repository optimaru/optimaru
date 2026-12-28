from ..._constraint import Constraint


class UnassignedTasksCost(Constraint):
    """Tasks in no employee's list, as one total. Default: medium, weight 1.

    The medium level is folded in below hard (``engine.hard = hard * 10^9 + medium``), so a missing skill always
    counts more.
    """

    name = "unassigned_tasks_cost"
    label_en = "Unassigned tasks"
    label_ko = "미배정 작업"
    description_en = (
        "The number of tasks on no employee's list, on the medium level (below the missing skills, "
        "above every soft term). One unit of cost is one unassigned task; 0 means every task is assigned."
    )
    description_ko = (
        "어느 직원의 목록에도 들어가지 않은 작업의 수를 미디엄 수준에서 셉니다(이 수준은 빠진 기술보다 낮고 "
        "모든 소프트 항목보다 높습니다). 미배정 작업 1개가 비용 1이며, 0이면 모든 작업이 배정된 상태입니다."
    )
