from ..._constraint import Constraint


class SpeakerPreferredRoomTagsCost(Constraint):
    """Tags a speaker prefers that the assigned room lacks. Valued by tags × duration. Default: soft, weight 20."""

    name = "speaker_preferred_room_tags_cost"
    label_en = "Speaker preferred room tags"
    label_ko = "발표자 선호 방 태그"
    description_en = (
        "For each speaker of each talk, the number of the speaker's preferred room tags the assigned room lacks, times "
        "the timeslot's duration in minutes. 0 means every speaker's preferred room tags are present."
    )
    description_ko = (
        "발표마다 각 발표자의 선호 방 태그 가운데 배정된 방에 없는 태그 수에 시간대 길이(분)를 곱해 더합니다. 0이면 "
        "모든 발표자의 선호 방 태그가 갖춰져 있습니다."
    )
