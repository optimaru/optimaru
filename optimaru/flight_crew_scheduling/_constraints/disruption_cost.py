from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Flight assignments on another crew member than in a reference plan (minimal-disruption replanning).
    Default: soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `FlightCrewScheduleModel` (or its
    dict), matched by flight assignment id; per crew member (employee), the flight assignments they held
    in the reference that went to another crew member or became unassigned."""

    description_en = (
        "Flight assignments (seats) given to another crew member than in the reference plan, or left unassigned, "
        "counted at the crew member who held them. Assignments the reference leaves unassigned never count; 0 "
        "means every seat keeps its reference crew member."
    )
    description_ko = (
        "기준 계획과 다른 승무원에게 배정되었거나 미배정으로 남은 비행 배정(좌석)의 수입니다. 기준 계획의 승무원별로 "
        "집계합니다. 기준 계획에서 미배정이던 배정은 세지 않으며, 0이면 모든 좌석이 기준 계획의 승무원을 그대로 "
        "유지합니다."
    )
