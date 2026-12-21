from ..._constraint import Constraint


class MeetingOverlapCost(Constraint):
    """Grains in which any two meetings run at once. Default: soft, weight 10.

    Regardless of room or attendees. Spreads the calendar so meetings someone might
    want to attend both of do not overlap."""

    name = "meeting_overlap_cost"
    label_en = "Meeting overlap"
    label_ko = "회의 시간 겹침"
    description_en = (
        "Time grains during which any two meetings run at once, regardless of room or attendees, summed "
        "over the pairs. One unit of cost is one overlapping grain; 0 means no two meetings overlap."
    )
    description_ko = (
        "회의실이나 참석자와 관계없이 두 회의가 동시에 진행되는 시간 그레인을 쌍마다 더합니다. "
        "겹치는 그레인 1개가 비용 1이며, 0이면 시간이 겹치는 회의가 없습니다."
    )
