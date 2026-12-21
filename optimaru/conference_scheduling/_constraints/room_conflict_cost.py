from ..._constraint import Constraint


class RoomConflictCost(Constraint):
    """Two talks in overlapping timeslots sharing a room. Valued by overlapping minutes. Default: hard, weight 1'000."""

    name = "room_conflict_cost"
    label_en = "Room conflict"
    label_ko = "방 중복 사용"
    description_en = (
        "The overlapping minutes of every pair of talks that share a room in overlapping timeslots. 0 means no room "
        "hosts two talks at once."
    )
    description_ko = (
        "같은 방에서 시간이 겹치는 발표 쌍마다 겹치는 시간(분)을 더합니다. 0이면 한 방에서 두 발표가 동시에 열리지 "
        "않습니다."
    )
