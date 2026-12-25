from ..._constraint import Constraint


class LastAssignmentNotArrivingAtHomeCost(Constraint):
    """The last assignment not arriving at the home airport. Default: soft, weight 1000.

    The roster ends with the crew member stuck away from home. All ties at the latest
    departure time count."""

    name = "last_assignment_not_arriving_at_home_cost"
    label_en = "Last flight not to home"
    label_ko = "거점이 아닌 곳에서 일정 종료"
    description_en = (
        "Crew members whose latest flight lands at an airport other than their home airport, so the "
        "roster ends away from home; flights tied on the latest departure all count. One unit of cost "
        "is one such flight; 0 means every roster ends at home."
    )
    description_ko = (
        "승무원의 가장 늦은 항공편이 거점 공항이 아닌 곳에 도착해 일정이 거점 밖에서 끝나는 경우를 "
        "셉니다. 가장 늦은 출발 시각이 같은 항공편은 모두 셉니다. 해당 항공편마다 비용 1을 더하며, "
        "0이면 모든 승무원이 거점 공항에서 일정을 마칩니다."
    )
