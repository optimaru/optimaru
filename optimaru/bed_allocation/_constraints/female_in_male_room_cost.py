from ..._constraint import Constraint


class FemaleInMaleRoomCost(Constraint):
    """Nights a female patient spends in a MALE_ONLY room. Default: hard, weight 50."""

    name = "female_in_male_room_cost"
    label_en = "Female patient in a male-only room"
    label_ko = "남성 전용 병실의 여성 환자"
    description_en = (
        "The nights female patients spend in rooms limited to men. "
        "One unit of cost is one such night; 0 means no female patient is in a male-only room."
    )
    description_ko = (
        "여성 환자가 남성 전용 병실에서 지내는 밤을 모두 더합니다. "
        "비용은 그런 밤 1박당 1이며, 0이면 남성 전용 병실에 여성 환자가 없습니다."
    )
