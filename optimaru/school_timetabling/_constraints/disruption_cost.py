from ..._constraint import Disruption


class DisruptionCost(Disruption):
    """Weekly periods at another time than in a reference plan (minimal-disruption replanning). Default: soft,
    weight 1; in no default set.

    ``DisruptionCost(reference=earlier)`` with ``earlier`` a `TimetableResultModel` (or its dict, or any
    ``{"lessons": [...]}``) on the request path, matched by course id and slot (day, period), or a solved
    `Timetable` of the same problem on the compiled path: per time slot, the lessons (weekly periods of a
    course or parallel group) the reference placed there that are now at another time or unassigned."""

    description_en = (
        "Weekly periods of a course (or parallel group) placed at another time than in the reference plan, or "
        "left unassigned, counted at the time slot they left. Periods the reference does not place never count; 0 "
        "means every lesson keeps its reference time."
    )
    description_ko = (
        "기준 계획과 다른 시간에 배정되었거나 미배정으로 남은 강좌(또는 분반 묶음)의 수업 수입니다. 기준 계획의 "
        "시간(요일과 교시)별로 집계합니다. 기준 계획에서 시간이 없던 수업은 세지 않으며, 0이면 모든 수업이 기준 "
        "계획의 시간을 그대로 유지합니다."
    )
