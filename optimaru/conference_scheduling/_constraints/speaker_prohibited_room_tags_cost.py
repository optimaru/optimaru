from ..._constraint import Constraint


class SpeakerProhibitedRoomTagsCost(Constraint):
    """Tags a speaker prohibits that the assigned room carries. Valued by tags × duration. Default: hard, weight 1."""

    name = "speaker_prohibited_room_tags_cost"
    label_en = "Speaker prohibited room tags"
    label_ko = "발표자 금지 방 태그"
    description_en = (
        "For each speaker of each talk, the number of the speaker's prohibited room tags the assigned room carries, "
        "times the timeslot's duration in minutes. 0 means no speaker sits in a room with a tag they prohibit."
    )
    description_ko = (
        "발표마다 각 발표자의 금지 방 태그 가운데 배정된 방에 있는 태그 수에 시간대 길이(분)를 곱해 더합니다. 0이면 "
        "어느 발표자도 자신이 금지한 태그가 붙은 방에서 발표하지 않습니다."
    )
