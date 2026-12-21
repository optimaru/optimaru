from ..._constraint import Constraint


class RoomChangeCost(Constraint):
    """Shared attendees whose next meeting starts within two grains in a different room. Default: soft, weight 1.

    Unlike the three conflict constraints, this is not about overlap — it fires
    precisely when meetings do **not** overlap much (people have to pack up and walk)."""

    name = "room_change_cost"
    label_en = "Room change"
    label_ko = "회의실 이동"
    description_en = (
        "Attendees who have to switch rooms between close meetings: for every pair of meetings sharing "
        "attendees where the later one starts in a different room no more than two grains after the earlier "
        "one ends, the number of shared attendances. One unit of cost is one attendee's room switch; 0 means "
        "nobody changes rooms between close meetings."
    )
    description_ko = (
        "같은 참석자가 있는 두 회의에서 나중 회의가 앞 회의가 끝난 뒤 2그레인 안에 다른 회의실에서 시작하면, "
        "두 회의에 공통으로 참석하는 인원수만큼 비용을 더합니다. 참석자 한 명의 회의실 이동이 비용 1이며, "
        "0이면 가까운 회의 사이에 회의실을 옮기는 사람이 없습니다."
    )
