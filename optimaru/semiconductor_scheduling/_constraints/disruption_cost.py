from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Operations whose search value differs from a reference plan's (minimal-disruption replanning).
    Default: soft, weight 1; in no default set.

    The search value of an operation row is its machine option and its decode priority rank
    (``rank * K + slot``), so an operation counts when it moves to another machine or another place in
    the priority order. ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved
    `SemiconductorScheduleModel` (or its dict), matched by lot and operation id: its assignments become
    search values as a warm start reads them (the machine option, and the rank of the start time among
    the reference's operations); an operation it leaves out is new and never counts. A solve that warm
    starts from the same plan (`with_initial_solution`) starts at zero. A compiled reference holds
    search values only after a solve on it."""

    description_en = (
        "Operations whose machine or decode priority differs from the reference plan (the priority of a reference "
        "operation is the order of its start time), counted once per operation. Operations the reference does not "
        "schedule never count; 0 means every operation keeps its reference machine and priority."
    )
    description_ko = (
        "기준 계획과 장비나 디코딩 우선순위가 달라진 공정의 수입니다. 공정마다 한 번만 셉니다(기준 계획의 우선순위는 "
        "시작 시각의 순서입니다). 기준 계획에서 일정에 없던 공정은 세지 않으며, 0이면 모든 공정이 기준 계획의 장비와 "
        "우선순위를 그대로 유지합니다."
    )
