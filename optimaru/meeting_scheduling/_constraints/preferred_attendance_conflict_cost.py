from ..._constraint import Constraint


class PreferredAttendanceConflictCost(Constraint):
    """Overlapping grains of a person **preferred in both**. Default: medium, weight 1.

    Regrettable rather than impossible, so it sits at medium: below the hard constraints
    and above every soft convenience term. The weight is in medium units; the domain
    folds the medium level into the engine soft level as `medium * 1e6`."""

    name = "preferred_attendance_conflict_cost"
    label_en = "Preferred attendance conflict"
    label_ko = "선호 참석자 일정 충돌"
    description_en = (
        "A person who would prefer to attend two meetings that overlap, on the medium level: overlapping "
        "grains times the shared preferred attendees, summed over meeting pairs. One unit of cost is one "
        "person-grain; 0 means no such clash."
    )
    description_ko = (
        "겹치는 두 회의에 모두 선호로 참석하는 사람에 대해 겹치는 그레인 수와 공통 선호 참석자 수의 곱을 "
        "회의 쌍마다 더하며, 미디엄 수준에서 매깁니다. 참석자 1명의 1그레인 겹침이 비용 1이며, 0이면 이런 "
        "충돌이 없습니다."
    )
