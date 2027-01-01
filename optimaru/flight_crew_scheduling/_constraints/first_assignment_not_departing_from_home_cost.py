from ..._constraint import Constraint


class FirstAssignmentNotDepartingFromHomeCost(Constraint):
    """First assignments that do not depart from the home airport. Default: soft, weight 1000.

    Every assignment at the crew member's earliest departure time counts.
    """

    name = "first_assignment_not_departing_from_home_cost"
    label_en = "First flight not from home"
    label_ko = "거점이 아닌 곳에서 일정 시작"
    description_en = (
        "Crew members whose earliest flight departs from an airport other than their home airport, so "
        "they must travel there first; flights tied on the earliest departure all count. One unit of "
        "cost is one such flight; 0 means every roster starts at home."
    )
    description_ko = (
        "승무원의 가장 이른 항공편이 거점 공항이 아닌 곳에서 출발해 먼저 그곳까지 가야 하는 경우의 수입니다. 가장 이른 "
        "출발 시각이 같은 항공편이 여럿이면 모두 계산합니다. 해당 항공편마다 비용 1을 더하며, 0이면 모든 승무원이 거점 "
        "공항에서 일정을 시작합니다."
    )
