from ..._constraint import Constraint


class TalkUndesiredTimeslotTagsCost(Constraint):
    """Tags a talk would rather avoid that the assigned timeslot has. Valued by tags × duration. Default: soft,
    weight 20.
    """

    name = "talk_undesired_timeslot_tags_cost"
    label_en = "Talk undesired timeslot tags"
    label_ko = "발표 기피 시간대 태그"
    description_en = (
        "For each talk, the number of its undesired timeslot tags the assigned timeslot carries, times the timeslot's "
        "duration in minutes. 0 means no talk sits in a timeslot with a tag it would rather avoid."
    )
    description_ko = (
        "발표마다 그 발표의 기피 시간대 태그 가운데 배정된 시간대에 있는 태그 수에 시간대 길이(분)를 곱해 더합니다. "
        "0이면 피하고 싶은 태그가 붙은 시간대에 배정된 발표가 없습니다."
    )
