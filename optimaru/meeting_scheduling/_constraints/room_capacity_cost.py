from ..._constraint import Constraint


class RoomCapacityCost(Constraint):
    """Seats missing in the assigned room for the attendees. Default: hard, weight 1."""

    name = "room_capacity_cost"
    label_en = "Room capacity"
    label_ko = "회의실 수용 인원"
    description_en = (
        "Seats a room is short for the meeting placed in it: required plus preferred attendees minus the "
        "room's capacity, summed over meetings. One unit of cost is one missing seat; 0 means every meeting "
        "fits its room."
    )
    description_ko = (
        "회의마다 필수·선호 참석자 수가 배정된 회의실의 수용 인원을 넘는 만큼을 모두 더합니다. "
        "모자란 좌석 1개가 비용 1이며, 0이면 모든 회의가 배정된 회의실에 수용됩니다."
    )
