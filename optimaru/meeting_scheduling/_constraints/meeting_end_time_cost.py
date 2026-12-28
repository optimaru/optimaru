from ..._constraint import Constraint


class MeetingEndTimeCost(Constraint):
    """The last grain index of each meeting, which moves the schedule to the front of the calendar. Default: soft,
    weight 1.
    """

    name = "meeting_end_time_cost"
    label_en = "Meeting end time"
    label_ko = "회의 종료 시점"
    description_en = (
        "The last grain index of every meeting, summed, which pulls the schedule toward the front of the "
        "calendar. One unit of cost is one grain index; 0 only when every meeting ends on grain 0."
    )
    description_ko = (
        "모든 회의의 마지막 그레인 인덱스를 더해 일정을 달력 앞쪽으로 당깁니다. "
        "그레인 인덱스 1이 비용 1이며, 모든 회의가 0번 그레인에서 끝날 때만 0입니다."
    )
