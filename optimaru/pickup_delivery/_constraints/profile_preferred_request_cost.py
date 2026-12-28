from ..._constraint import Constraint


class ProfilePreferredRequestCost(Constraint):
    """Stops of requests that some vehicle's profile prefers (`TravelProfile.preferred_requests`), on a vehicle
    whose profile does not; a whole request costs 2. Default: soft, weight 300.

    At weight 300 per stop, against 1 per driving second of `travel_time_cost`, another vehicle takes such a
    request only when that saves more than ten minutes of driving. An unassigned request costs nothing here, and
    a profile no vehicle drives on prefers nothing. A request with preferred requests needs this constraint
    among its constraints (ValueError otherwise).
    """

    name = "profile_preferred_request_cost"
    label_en = "Preferred requests"
    label_ko = "선호 요청"
    description_en = (
        "Stops of requests that some vehicle's travel profile lists in `preferred_requests` but that a "
        "vehicle whose profile does not prefer them carries. Each such stop adds 1 to the cost, so a whole "
        "request counts 2; 0 means every preferred request rides a vehicle that prefers it, or stays "
        "unassigned. The default weight, 300 per stop, trades one such request for ten minutes of driving."
    )
    description_ko = (
        "어느 차량의 이동 프로필에든 `preferred_requests`로 지정된 요청을 해당 요청을 선호하지 않는 차량에 "
        "배정하면 정차지마다 비용 1을 더합니다. 픽업과 배송이 모두 배정된 요청의 비용은 2입니다. "
        "비용이 0이면 각 선호 요청이 해당 요청을 선호하는 차량에 배정되었거나 미배정 상태입니다. "
        "기본 가중치에서는 요청 하나의 가중 비용이 주행 시간 10분의 비용과 같습니다."
    )
