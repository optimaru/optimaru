from ..._constraint import Constraint


class LargerRoomCapacityCost(Constraint):
    """For every room strictly larger than the assigned one, the capacity difference. Default: soft, weight 1.

    Fills big rooms first and leaves small rooms for meetings that only fit there.
    Per-room totals are precomputed by `ScoreCalculator::prepare`. Not a capacity
    overflow (that is `room_capacity_cost`)."""

    name = "larger_room_capacity_cost"
    label_en = "Larger rooms left free"
    label_ko = "더 큰 회의실의 남는 좌석"
    description_en = (
        "For each meeting, the capacity of every strictly larger room minus the capacity of its own room, "
        "summed, so the big rooms fill first and the small ones stay free for meetings that only fit there. "
        "One unit of cost is one seat; 0 means the meeting sits in a largest room. This is not a capacity "
        "overflow (see `room_capacity_cost`)."
    )
    description_ko = (
        "회의마다 배정된 회의실보다 큰 회의실 각각과의 수용 인원 차이를 더해, 큰 회의실부터 채우고 작은 "
        "회의실은 그곳에만 맞는 회의를 위해 남겨 둡니다. 좌석 1개가 비용 1이며, 0이면 회의가 가장 큰 "
        "회의실에 있습니다. 수용 인원 초과와는 다른 제약입니다(`room_capacity_cost` 참고)."
    )
