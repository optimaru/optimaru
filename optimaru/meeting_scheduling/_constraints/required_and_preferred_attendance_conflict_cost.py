from ..._constraint import Constraint


class RequiredAndPreferredAttendanceConflictCost(Constraint):
    """Overlapping grains of a person required in one meeting and preferred in the other. Default: medium, weight
    1.

    The weight is in medium units: one is 1e6 on the engine's soft level.
    """

    name = "required_and_preferred_attendance_conflict_cost"
    label_en = "Required and preferred attendance conflict"
    label_ko = "필수·선호 참석자 일정 충돌"
    description_en = (
        "A person required at one meeting and preferred at another that overlaps it, on the medium level: "
        "overlapping grains times such attendees, in both directions, summed over meeting pairs. One unit "
        "of cost is one person-grain; 0 means no such clash."
    )
    description_ko = (
        "한 회의에는 필수로, 겹치는 다른 회의에는 선호로 참석하는 사람에 대해 겹치는 그레인 수와 그런 참석자 수의 "
        "곱을 양방향으로 회의 쌍마다 더하며, 미디엄 수준에서 계산합니다. 참석자 1명이 1그레인 겹칠 때마다 비용 "
        "1이며, 0이면 이런 충돌이 없습니다."
    )
