from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Meetings in another (time grain, room) than in a reference plan (minimal-disruption replanning).
    Default: soft, weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a solved `MeetingScheduleModel` (or its dict),
    matched by meeting assignment id (its time grains and rooms in the same order, as
    `with_initial_solution` requires); per (starting time grain, room) cell, the meetings that started there
    in the reference and now start elsewhere or are unassigned. A meeting moved by one grain in the same
    room counts too."""

    description_en = (
        "Meetings given another starting time grain or another room than in the reference plan, or left "
        "unassigned, counted at the (time grain, room) they left. Meetings the reference leaves unassigned never "
        "count; 0 means every meeting keeps its reference time and room."
    )
    description_ko = (
        "기준 계획과 다른 시작 시간 그레인이나 다른 회의실로 배정되었거나 미배정으로 남은 회의의 수입니다. 기준 "
        "계획의 (시간 그레인, 회의실)별로 집계합니다. 기준 계획에서 미배정이던 회의는 세지 않으며, 0이면 모든 회의가 "
        "기준 계획의 시간과 회의실을 그대로 유지합니다."
    )
