from ..._constraint import Constraint


class UsedLengthCost(Constraint):
    """How far each load reaches from the closed end. Default: soft, weight 0 (opt-in).

    The loading metres of a cargo space, in the caller's length unit. Give it a weight
    to pack towards the closed end."""

    name = "used_length_cost"
    label_en = "Used length"
    label_ko = "사용 길이"
    description_en = (
        "For each container, how far its load reaches from the closed end along the length "
        "(the largest x + placed length), in the length unit of the input. One unit of cost is "
        "one length unit; 0 for an empty container. Off until it is given a weight."
    )
    description_ko = (
        "컨테이너마다 적재물이 안쪽 끝에서 길이 방향으로 얼마나 뻗어 있는지(x + 놓인 길이의 "
        "최댓값)를 입력의 길이 단위로 더합니다. 길이 1단위가 비용 1이며, 빈 컨테이너는 0입니다. "
        "가중치를 주기 전에는 꺼져 있습니다."
    )
