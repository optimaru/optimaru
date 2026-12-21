from ..._constraint import ListDisruption


class DisruptionCost(ListDisruption):
    """Jobs on another line than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `PackagingScheduleModel` (or its
    dict), matched by line and job id: per line, the jobs its reference job list held that left it (to
    another line, or unassigned). ``predecessor_weight`` adds that much per job whose predecessor on its
    line changed (0.0 by default). Pinned jobs never count (the engine does not see them), and the
    line operators, which the default solve also moves, are not compared."""

    description_en = (
        "Jobs scheduled on another packaging line than in the reference plan, or left unassigned, counted at the "
        "line they left; with predecessor_weight, also that much per job whose predecessor (the job before it, or "
        "the start of the line) changed. Jobs the reference does not schedule never count; 0 means every line "
        "keeps its reference jobs."
    )
    description_ko = (
        "기준 계획과 다른 포장 라인에 배정되었거나 미배정으로 남은 작업의 수로, 작업이 떠난 라인에서 "
        "셉니다. predecessor_weight를 주면 바로 앞 작업(또는 라인의 시작)이 바뀐 "
        "작업마다 그만큼 더합니다. 기준 계획에서 라인에 없던 작업은 세지 않으며, 0이면 모든 라인이 "
        "기준 계획의 작업을 그대로 유지합니다."
    )
