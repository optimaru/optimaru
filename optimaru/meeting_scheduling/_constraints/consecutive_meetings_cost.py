from ..._constraint import Constraint


class ConsecutiveMeetingsCost(Constraint):
    """Two meetings back to back without a single grain between. Default: soft, weight 100.

    The most expensive soft term of the provider — a day packed with gapless meetings
    is what attendees actually complain about. Any two adjacent meetings count,
    whatever their rooms and attendees."""

    name = "consecutive_meetings_cost"
    label_en = "Back-to-back meetings"
    label_ko = "쉬는 시간 없는 연속 회의"
    description_en = (
        "Pairs of meetings scheduled back to back (one ends at the grain the other starts), whatever their "
        "rooms and attendees. One unit of cost is one such pair; 0 means every meeting is followed by a break."
    )
    description_ko = (
        "회의실이나 참석자와 관계없이, 한 회의가 끝나는 그레인에 다른 회의가 바로 시작하는 회의 쌍을 셉니다. "
        "해당 쌍마다 비용 1을 더하며, 0이면 모든 회의 사이에 쉬는 시간이 있습니다."
    )
