from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Tasks on another station than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `AssemblyLineBalancingProblemModel` (or its
    dict), matched by task id: per station, the tasks it held in the reference that left it."""

    description_en = (
        "Tasks assigned to another station than in the reference plan, counted at the station they left. Tasks "
        "the reference does not assign never count; 0 means every task keeps its reference station."
    )
    description_ko = (
        "기준 계획과 다른 작업장에 배정된 작업의 수입니다. 기준 계획의 작업장별로 집계합니다. 기준 계획에서 배정되지 "
        "않은 작업은 세지 않으며, 0이면 모든 작업이 기준 계획의 작업장에 그대로 있습니다."
    )
