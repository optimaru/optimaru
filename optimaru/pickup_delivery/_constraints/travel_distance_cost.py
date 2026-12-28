from ..._constraint import Constraint


class TravelDistanceCost(Constraint):
    """Driving meters per vehicle, start depot -> stops (-> end depot). Default: soft, weight 0 (opt-in).

    The meters come from the vehicle's travel profile; an idle vehicle costs nothing. A weight above 0 slows the
    search on long routes, because every move preview walks the whole route.
    """

    name = "travel_distance_cost"
    label_en = "Travel distance"
    label_ko = "운행 거리"
    description_en = (
        "Each vehicle's driving meters from its `start_depot` through its stops, plus the leg to its "
        "`end_depot` when it has one, from the distances of the vehicle's travel profile. One unit of "
        "cost is one meter; 0 means no vehicle drives. Opt-in: the default weight is 0."
    )
    description_ko = (
        "차량마다 출발 차고지(`start_depot`)에서 정차지들을 거쳐 가는 운행 거리(미터)를 차량의 이동 "
        "프로필 거리로 더합니다. 도착 차고지(`end_depot`)가 있으면 그곳까지의 구간도 셉니다. 1미터가 비용 "
        "1이며, 0이면 아무 차량도 운행하지 않습니다. 기본 가중치가 0이므로 가중치를 주어야 점수에 "
        "반영됩니다."
    )
