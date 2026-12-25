from ..._constraint import Constraint


class RoomCapacityCost(Constraint):
    """Special-room demand beyond the rooms of that type, per time. Default: hard, weight 1."""

    name = "room_capacity_cost"
    label_en = "Special-room capacity"
    label_ko = "특별실 수용량"
    description_en = (
        "Per special-room type and period, the lessons that need such a room beyond the rooms the school has. "
        "One unit of cost is one lesson without a room; 0 means every special-room lesson finds a room."
    )
    description_ko = (
        "특별실 종류와 교시마다 그 특별실이 필요한 수업 수가 보유한 특별실 수를 넘는 만큼입니다. 특별실을 배정받지 "
        "못한 수업 1개가 비용 1이며, 0이면 특별실이 필요한 수업이 모두 특별실을 배정받습니다."
    )
