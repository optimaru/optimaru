from ..._constraint import Constraint


class UnassignedJobsCost(Constraint):
    """Production minutes of jobs on no packaging line. Default: medium, weight 1 (medium units).

    Dropping a long job hurts more than dropping a short one. A job can be in no list
    at all (the initial state before the construction heuristic), so the condition is
    "on no line", which is global rather than a property of any single unit. The
    domain's medium fold (``medium * 10^10`` into soft) lives in the domain, not in the
    weight."""

    name = "unassigned_jobs_cost"
    label_en = "Unassigned jobs"
    label_ko = "미배정 작업"
    description_en = (
        "The production minutes of every job left on no packaging line, so leaving out a long "
        "job costs more than a short one. One unit of cost is one unscheduled production "
        "minute; 0 means every job is on a line."
    )
    description_ko = (
        "어느 포장 라인에도 배정되지 않은 작업의 생산 시간(분)을 모두 더합니다. 따라서 긴 작업을 빼면 짧은 "
        "작업을 뺄 때보다 비용이 큽니다. 배정되지 않은 작업의 생산 시간 1분이 비용 1이며, 0이면 모든 작업이 "
        "라인에 배정되어 있습니다."
    )
