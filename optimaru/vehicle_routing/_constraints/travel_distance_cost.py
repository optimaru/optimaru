from ..._constraint import Constraint


class TravelDistanceCost(Constraint):
    """Driving meters per vehicle, start depot -> visits (-> end depot), times its ``unit_distance_cost`` (default
    1). Default: soft, weight 0 (opt-in).

    The meters come from the vehicle's travel profile; an idle vehicle costs nothing. A weight above 0 slows the
    search on long routes, because every move preview walks the whole route.
    """

    name = "travel_distance_cost"
    label_en = "Travel distance"
    label_ko = "운행 거리"
    description_en = (
        "Each vehicle's driving meters from its `start_depot` through its visits, plus the leg to its "
        "`end_depot` when it has one, from the distances of the vehicle's travel profile, times the "
        "vehicle's `unit_distance_cost`. One unit of cost is one meter at the default "
        "`unit_distance_cost` of 1; 0 means no vehicle drives. Opt-in: the default weight is 0."
    )
    description_ko = (
        "차량마다 출발 차고지(`start_depot`)에서 방문지들을 거쳐 가는 운행 거리(미터)를 차량의 이동 "
        "프로필 거리로 더합니다. 도착 차고지(`end_depot`)가 있으면 그곳까지의 구간도 셉니다. 차량마다 "
        "운행 거리에 그 차량의 `unit_distance_cost`(미터당 비용)를 곱하며, 기본값 1에서는 1미터가 비용 "
        "1입니다. 0이면 아무 차량도 운행하지 않습니다. 기본 가중치가 0이므로 쓰려면 가중치를 직접 지정해야 "
        "합니다."
    )
