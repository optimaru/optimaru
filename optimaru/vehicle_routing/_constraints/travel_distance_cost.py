from ..._constraint import Constraint


class TravelDistanceCost(Constraint):
    """Driving meters per vehicle, start depot -> visits (-> end depot). Default: soft, weight 0 (opt-in).

    Read from the distance matrix of the vehicle's travel profile, each meter priced at the
    vehicle's ``unit_distance_cost`` (1 by default); an idle vehicle drives nothing.
    Its move previews walk the candidate route (``travel_time_cost`` answers from prefix sums),
    so weighing it in slows the search on long routes."""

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
