from ..._constraint import Constraint


class SpeakerRequiredRoomTagsCost(Constraint):
    """Tags a speaker requires that the assigned room lacks. Valued by tags × duration. Default: hard, weight 1."""

    name = "speaker_required_room_tags_cost"
    label_en = "Speaker required room tags"
    label_ko = "발표자 필수 방 태그"
    description_en = (
        "For each speaker of each talk, the number of the speaker's required room tags the assigned room lacks, times "
        "the timeslot's duration in minutes. 0 means every speaker's required room tags are present."
    )
    description_ko = (
        "발표마다 각 발표자의 필수 방 태그 가운데 배정된 방에 없는 태그 수에 시간대 길이(분)를 곱해 더합니다. 0이면 "
        "모든 발표자의 필수 방 태그가 갖춰져 있습니다."
    )
