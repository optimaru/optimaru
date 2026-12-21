from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Jobs scheduled in another execution mode or with another delay than in a reference plan
    (minimal-disruption replanning). Default: soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `ProjectJobScheduleModel` (or its
    dict), matched by allocation id: 1 per allocation whose (execution mode, delay) pair differs from
    the reference, counted at the (mode, delay) value it left. SOURCE/SINK and pinned allocations keep
    their value, so they never count."""

    description_en = (
        "Jobs whose execution mode or delay differs from the reference plan, counted once per job. Jobs the "
        "reference leaves unplanned never count; 0 means every job keeps its reference mode and delay."
    )
    description_ko = (
        "기준 계획과 실행 모드나 지연 일수가 달라진 작업의 수로, 작업마다 한 번 셉니다. 기준 계획에서 "
        "정해지지 않은 작업은 세지 않으며, 0이면 모든 작업이 기준 계획의 실행 모드와 지연 일수를 "
        "그대로 유지합니다."
    )
