from ..._constraint import Constraint


class TalkPreferredTimeslotTagsCost(Constraint):
    """Tags a talk prefers that the assigned timeslot lacks. Valued by tags × duration. Default: soft, weight 20."""

    name = "talk_preferred_timeslot_tags_cost"
    label_en = "Talk preferred timeslot tags"
    label_ko = "발표 선호 시간대 태그"
    description_en = (
        "For each talk, the number of its preferred timeslot tags the assigned timeslot lacks, times the timeslot's "
        "duration in minutes. 0 means every talk's preferred timeslot tags are present."
    )
    description_ko = (
        "발표마다 그 발표의 선호 시간대 태그 가운데 배정된 시간대에 없는 태그 수에 시간대 길이(분)를 곱해 더합니다. "
        "0이면 모든 발표의 선호 시간대 태그가 갖춰져 있습니다."
    )
