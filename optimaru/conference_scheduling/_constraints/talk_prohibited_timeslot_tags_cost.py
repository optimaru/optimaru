from ..._constraint import Constraint


class TalkProhibitedTimeslotTagsCost(Constraint):
    """Tags a talk prohibits that the assigned timeslot carries. Valued by tags × duration. Default: hard, weight 1."""

    name = "talk_prohibited_timeslot_tags_cost"
    label_en = "Talk prohibited timeslot tags"
    label_ko = "발표 금지 시간대 태그"
    description_en = (
        "For each talk, the number of its prohibited timeslot tags the assigned timeslot carries, times the timeslot's "
        "duration in minutes. 0 means no talk sits in a timeslot with a tag it prohibits."
    )
    description_ko = (
        "발표마다 그 발표의 금지 시간대 태그 가운데 배정된 시간대에 있는 태그 수에 시간대 길이(분)를 곱해 더합니다. "
        "0이면 금지 태그가 붙은 시간대에 배정된 발표가 없습니다."
    )
