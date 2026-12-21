from ..._constraint import Constraint


class ProfilePreferredRequestCost(Constraint):
    """Stops of preferred requests on a vehicle whose profile does not prefer them. Default: soft, weight 300.

    `TravelProfile.preferred_requests` names the requests that should go to a vehicle on the
    profile. A request some vehicle's profile prefers costs one unit per stop on a vehicle
    whose profile does not prefer it, 2 for the whole request; an unassigned request is left
    to `unassigned_requests_cost`. At weight 300 per stop against `travel_time_cost`'s 1 per
    driving second, a vehicle that does not prefer a request takes it only when that saves
    more than ten minutes of driving. A request whose vehicles drive on a profile with
    preferred requests needs this constraint among its constraints (ValueError otherwise);
    a profile no vehicle drives on prefers nothing. Engine-only (no CP-SAT plugin)."""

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
