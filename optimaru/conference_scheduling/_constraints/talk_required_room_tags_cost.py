from ..._constraint import Constraint


class TalkRequiredRoomTagsCost(Constraint):
    """Tags a talk requires that the assigned room lacks. Valued by tags × duration. Default: hard, weight 1."""

    name = "talk_required_room_tags_cost"
    label_en = "Talk required room tags"
    label_ko = "발표 필수 방 태그"
    description_en = (
        "For each talk, the number of its required room tags the assigned room lacks, times the timeslot's duration in "
        "minutes. 0 means every talk's required room tags are present."
    )
    description_ko = (
        "발표마다 그 발표의 필수 방 태그 가운데 배정된 방에 없는 태그 수에 시간대 길이(분)를 곱해 더합니다. 0이면 모든 "
        "발표의 필수 방 태그가 갖춰져 있습니다."
    )
