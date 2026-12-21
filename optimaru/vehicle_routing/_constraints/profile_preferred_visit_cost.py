from ..._constraint import Constraint


class ProfilePreferredVisitCost(Constraint):
    """Preferred visits served by a vehicle whose profile does not prefer them. Default: soft, weight 600.

    `TravelProfile.preferred_visits` names the visits that should go to a vehicle on the
    profile. A visit some vehicle's profile prefers costs one unit when a vehicle whose
    profile does not prefer it serves it; an unassigned visit is left to
    `unassigned_visits_cost`. At weight 600 against `travel_time_cost`'s 1 per driving
    second, a vehicle that does not prefer a visit takes it only when that saves more than
    ten minutes of driving. A request whose vehicles drive on a profile with preferred visits
    needs this constraint among its constraints (ValueError otherwise); a profile no vehicle
    drives on prefers nothing. Engine-only (no CP-SAT plugin)."""

    name = "profile_preferred_visit_cost"
    label_en = "Preferred visits"
    label_ko = "선호 방문지"
    description_en = (
        "Visits that some vehicle's travel profile lists in `preferred_visits` but that a vehicle "
        "whose profile does not prefer them serves. Each such visit adds 1 to the cost; 0 means every "
        "preferred visit rides a vehicle that prefers it, or stays unassigned. The default weight, 600, "
        "trades one such visit for ten minutes of driving."
    )
    description_ko = (
        "어느 차량의 이동 프로필에든 `preferred_visits`로 지정된 방문지를 해당 방문지를 선호하지 않는 차량에 "
        "배정하면 방문지마다 비용 1을 더합니다. 비용이 0이면 각 선호 방문지가 해당 방문지를 선호하는 차량에 "
        "배정되었거나 미배정 상태입니다. 기본 가중치에서는 방문지 하나의 가중 비용이 주행 시간 10분의 비용과 같습니다."
    )
