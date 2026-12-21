from ..._constraint import Constraint


class TalkTypeIncompatibilityCost(Constraint):
    """Talks placed in a timeslot or room that does not accept their talk type. Every
    (timeslot, room) cell is open to every talk in the search, so the prohibition
    is expressed as a cost. Default: hard, weight 100'000."""

    name = "talk_type_incompatibility_cost"
    label_en = "Talk type incompatibility"
    label_ko = "발표 유형 불일치"
    description_en = (
        "For each talk whose timeslot does not accept its talk type, the timeslot's duration in minutes (at least 1), "
        "and the same again when its room does not. 0 means every talk sits in a timeslot and a room that accept its "
        "type."
    )
    description_ko = (
        "발표 유형을 허용하지 않는 시간대에 배정된 발표마다 그 시간대의 길이(분, 최소 1)를 더하고, 배정된 방이 그 "
        "유형을 허용하지 않을 때도 같은 값을 더합니다. 0이면 모든 발표가 자기 유형을 허용하는 시간대와 방에 배정되어 "
        "있습니다."
    )
