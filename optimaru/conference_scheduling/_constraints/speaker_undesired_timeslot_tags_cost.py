from ..._constraint import Constraint


class SpeakerUndesiredTimeslotTagsCost(Constraint):
    """Tags a speaker would rather avoid that the assigned timeslot has. Valued by tags × duration. Default: soft,
    weight 20.
    """

    name = "speaker_undesired_timeslot_tags_cost"
    label_en = "Speaker undesired timeslot tags"
    label_ko = "발표자 기피 시간대 태그"
    description_en = (
        "For each speaker of each talk, the number of the speaker's undesired timeslot tags the assigned timeslot "
        "carries, times the timeslot's duration in minutes. 0 means no speaker sits in a timeslot with a tag they "
        "would rather avoid."
    )
    description_ko = (
        "발표마다 각 발표자의 기피 시간대 태그 가운데 배정된 시간대에 있는 태그 수에 시간대 길이(분)를 곱해 더합니다. "
        "0이면 어느 발표자도 피하고 싶은 태그가 붙은 시간대에 발표하지 않습니다."
    )
