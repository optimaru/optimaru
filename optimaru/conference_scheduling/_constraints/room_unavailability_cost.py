from ..._constraint import Constraint


class RoomUnavailabilityCost(Constraint):
    """Talks placed in a room that is unavailable in that timeslot. Default: hard, weight 100'000."""

    name = "room_unavailability_cost"
    label_en = "Room unavailability"
    label_ko = "방 사용 불가"
    description_en = (
        "The timeslot's duration in minutes for each talk placed in a room that is unavailable during that timeslot. 0 "
        "means no talk uses an unavailable room."
    )
    description_ko = (
        "그 시간대에 사용할 수 없는 방에 배정된 발표마다 시간대의 길이(분)를 더합니다. 0이면 사용할 수 없는 방에 "
        "배정된 발표가 없습니다."
    )
