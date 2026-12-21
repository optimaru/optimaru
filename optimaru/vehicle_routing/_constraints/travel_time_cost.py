from ..._constraint import Constraint


class TravelTimeCost(Constraint):
    """Driving seconds per vehicle, start depot -> visits (-> end depot). Default: soft, weight 1.

    An idle vehicle drives nothing, so it costs nothing."""

    name = "travel_time_cost"
    label_en = "Travel time"
    label_ko = "운행 시간"
    description_en = (
        "Each vehicle's driving seconds from its `start_depot` through its visits, plus the leg to its "
        "`end_depot` when it has one. One unit of cost is one second of driving; "
        "0 means no vehicle drives."
    )
    description_ko = (
        "차량마다 출발 차고지(`start_depot`)에서 방문지들을 거쳐 가는 운행 시간(초)을 더합니다. 도착 "
        "차고지(`end_depot`)가 있으면 그곳까지의 구간도 셉니다. 운행 1초가 비용 1이며, 0이면 아무 차량도 운행하지 "
        "않습니다."
    )
