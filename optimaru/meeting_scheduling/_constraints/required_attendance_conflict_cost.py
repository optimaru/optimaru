from ..._constraint import Constraint


class RequiredAttendanceConflictCost(Constraint):
    """Overlapping grains of a person **required in both** meetings. Default: hard, weight 1.

    Someone who must be in two meetings at once makes the schedule impossible, so it
    is hard. A meeting listing the same person as required twice folds in here too."""

    name = "required_attendance_conflict_cost"
    label_en = "Required attendance conflict"
    label_ko = "필수 참석자 일정 충돌"
    description_en = (
        "A person required at two meetings that overlap: overlapping grains times the shared required "
        "attendees, summed over meeting pairs. One unit of cost is one person-grain; 0 means no required "
        "attendee is double-booked."
    )
    description_ko = (
        "겹치는 두 회의에 모두 필수로 참석해야 하는 사람에 대해, 겹치는 그레인 수와 공통 필수 참석자 수의 "
        "곱을 회의 쌍마다 더합니다. 참석자 1명의 1그레인 겹침이 비용 1이며, 0이면 일정이 겹친 필수 참석자가 "
        "없습니다."
    )
