from ..._constraint import Constraint


class RoomConflictCost(Constraint):
    """Grains in which two meetings use the same room at the same time. Default: hard, weight 1."""

    name = "room_conflict_cost"
    label_en = "Room conflict"
    label_ko = "회의실 중복 예약"
    description_en = (
        "Two meetings using the same room at the same time: the time grains each such pair overlaps, summed "
        "over the pairs. One unit of cost is one overlapping grain; 0 means no room is double-booked."
    )
    description_ko = (
        "같은 회의실을 같은 시간에 쓰는 두 회의가 겹치는 시간 그레인을 쌍마다 더합니다. "
        "겹치는 그레인 1개가 비용 1이며, 0이면 중복 예약된 회의실이 없습니다."
    )
