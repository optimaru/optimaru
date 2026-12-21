from ..._constraint import Constraint


class SpeakerProhibitedTimeslotTagsCost(Constraint):
    """Tags a speaker prohibits that the assigned timeslot carries. Valued by tags × duration.
    Default: hard, weight 1."""

    name = "speaker_prohibited_timeslot_tags_cost"
    label_en = "Speaker prohibited timeslot tags"
    label_ko = "발표자 금지 시간대 태그"
    description_en = (
        "For each speaker of each talk, the number of the speaker's prohibited timeslot tags the assigned timeslot "
        "carries, times the timeslot's duration in minutes. 0 means no speaker sits in a timeslot with a tag they "
        "prohibit."
    )
    description_ko = (
        "발표마다 각 발표자의 금지 시간대 태그 가운데 배정된 시간대에 있는 태그 수에 시간대 길이(분)를 곱해 더합니다. "
        "0이면 어느 발표자도 자신이 금지한 태그가 붙은 시간대에 발표하지 않습니다."
    )
