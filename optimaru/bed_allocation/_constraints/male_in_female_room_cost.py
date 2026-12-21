from ..._constraint import Constraint


class MaleInFemaleRoomCost(Constraint):
    """Nights a male patient spends in a FEMALE_ONLY room. Default: hard, weight 50."""

    name = "male_in_female_room_cost"
    label_en = "Male patient in a female-only room"
    label_ko = "여성 전용 병실의 남성 환자"
    description_en = (
        "The nights male patients spend in rooms limited to women. "
        "One unit of cost is one such night; 0 means no male patient is in a female-only room."
    )
    description_ko = (
        "남성 환자가 여성 전용 병실에서 지내는 밤을 모두 더합니다. "
        "비용은 그런 밤 1박당 1이며, 0이면 여성 전용 병실에 남성 환자가 없습니다."
    )
