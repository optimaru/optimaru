from ..._constraint import ListDisruption


class DisruptionCost(ListDisruption):
    """Tasks on another employee than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `TaskAssigningSolutionModel` (or its
    dict), matched by employee and task id: per employee, the tasks its reference queue held that left
    it (to another employee, or unassigned). ``predecessor_weight`` adds that much per task whose
    predecessor in its employee's queue changed (0.0 by default)."""

    description_en = (
        "Tasks assigned to another employee than in the reference plan, or left unassigned, counted at the "
        "employee they left; with predecessor_weight, also that much per task whose predecessor (the task before "
        "it, or the start of the queue) changed. Tasks the reference does not assign never count; 0 means every "
        "employee keeps its reference tasks."
    )
    description_ko = (
        "기준 계획과 다른 직원에게 배정되었거나 미배정으로 남은 작업의 수로, 작업이 떠난 직원에서 "
        "셉니다. predecessor_weight를 주면 바로 앞 작업(또는 작업 목록의 시작)이 바뀐 "
        "작업마다 그만큼 더합니다. 기준 계획에서 배정되지 않은 작업은 세지 않으며, 0이면 모든 직원이 "
        "기준 계획의 작업을 그대로 유지합니다."
    )
