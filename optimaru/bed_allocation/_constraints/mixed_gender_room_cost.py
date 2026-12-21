from ..._constraint import Constraint


class MixedGenderRoomCost(Constraint):
    """Nights in which men and women share a SAME_GENDER room. Default: hard, weight 1000.

    The pairing is per room while the calculator's unit is the bed, so this is a global constraint."""

    name = "mixed_gender_room_cost"
    label_en = "Mixed genders in a same-gender room"
    label_ko = "동성 병실의 혼성 배정"
    description_en = (
        "Nights on which a male and a female patient share a same-gender room, summed over every "
        "such pair of stays. One unit of cost is one shared night; 0 means every same-gender room "
        "holds patients of one gender on each night."
    )
    description_ko = (
        "동성 병실에서 남성 환자와 여성 환자가 함께 지내는 밤을 그런 입원 쌍마다 모두 더합니다. "
        "비용은 함께 지내는 밤 1박당 1이며, 0이면 모든 동성 병실에 밤마다 한 성별의 환자만 있습니다."
    )
