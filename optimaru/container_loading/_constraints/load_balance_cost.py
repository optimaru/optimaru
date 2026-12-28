from ..._constraint import Constraint


class LoadBalanceCost(Constraint):
    """How far each load's centre of gravity is from the centre of the floor. Default: soft, weight 0 (off until
    picked with a weight).

    In thousandths of the container's half-diagonal: 0 is centred, 1000 a corner.
    """

    name = "load_balance_cost"
    label_en = "Load balance"
    label_ko = "적재 균형"
    description_en = (
        "For each container, the distance of its load's centre of gravity from the container's "
        "centre in the floor plane, in thousandths of the half-diagonal (0 = centred, 1000 = in "
        "a corner). 0 for a container whose placed items weigh nothing. Off until it is given a "
        "weight."
    )
    description_ko = (
        "컨테이너마다 적재물의 무게중심이 바닥 평면에서 컨테이너 중심으로부터 떨어진 거리를 "
        "반대각선의 천분율로 더합니다(0 = 중심, 1000 = 모서리). 놓인 물품의 무게가 0이면 "
        "0입니다. 가중치를 주기 전에는 꺼져 있습니다."
    )
