from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Jobs on another (start date, crew) than in a reference plan (minimal-disruption replanning).
    Default: soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `MaintenanceScheduleModel` (or its
    dict), matched by job id; per (start date, crew) cell, the jobs it held in the reference that moved
    (to another crew, another start date, or unassigned). A job that keeps its crew but starts on another
    day counts too."""

    description_en = (
        "Jobs given another crew or another start date than in the reference plan, or left unassigned, counted at "
        "the (start date, crew) they left. Jobs the reference leaves unassigned never count; 0 means every job "
        "keeps its reference crew and start date."
    )
    description_ko = (
        "기준 계획과 다른 작업조나 다른 시작일로 배정되었거나 미배정으로 남은 작업의 수입니다. 기준 계획의 (시작일, "
        "작업조)별로 집계합니다. 기준 계획에서 미배정이던 작업은 세지 않으며, 0이면 모든 작업이 기준 계획의 작업조와 "
        "시작일을 그대로 유지합니다."
    )
