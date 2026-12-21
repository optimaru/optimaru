from ..._constraint import Constraint


class PreferredMaxRoomCapacityCost(Constraint):
    """Nights spent in a room larger than the preferred capacity. Default: soft, weight 8."""

    name = "preferred_max_room_capacity_cost"
    label_en = "Preferred room size"
    label_ko = "선호 병실 규모"
    description_en = (
        "The nights patients spend in a room with a larger capacity than the most they prefer "
        "(a patient without a preference never counts). "
        "One unit of cost is one such night; 0 means every patient's room is small enough."
    )
    description_ko = (
        "환자가 선호하는 최대 인원보다 정원이 큰 병실에서 지내는 밤을 모두 더합니다. "
        "선호 인원을 정하지 않은 환자는 세지 않습니다. "
        "비용은 그런 밤 1박당 1이며, 0이면 모든 환자의 병실 정원이 선호 인원을 넘지 않습니다."
    )
