from ..._constraint import Constraint


class LargerRoomCapacityCost(Constraint):
    """The extra seats of every room larger than the assigned one, summed over those rooms. Default: soft, weight
    1.

    Fills large rooms first and leaves small ones for the meetings that fit only there. Missing seats are
    `RoomCapacityCost`.
    """

    name = "larger_room_capacity_cost"
    label_en = "Larger rooms left free"
    label_ko = "큰 회의실부터 사용"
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
