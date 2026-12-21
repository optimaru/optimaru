from ..._constraint import Constraint


class EmployeeUnavailabilityCost(Constraint):
    """Assignments touching a date the crew member is unavailable. Default: hard, weight 10.

    Caught if any calendar date the flight spans, from departure date to arrival date
    inclusive, is unavailable."""

    name = "employee_unavailability_cost"
    label_en = "Crew unavailability"
    label_ko = "승무원 근무 불가일"
    description_en = (
        "Assignments whose flight touches a day the crew member is unavailable, from the departure "
        "date through the arrival date. One unit of cost is one such assignment; 0 means nobody flies "
        "on a day they are unavailable."
    )
    description_ko = (
        "비행 기간(출발일부터 도착일까지)에 승무원이 근무할 수 없는 날이 하루라도 포함된 배정을 "
        "셉니다. 해당 배정마다 비용 1을 더하며, 0이면 아무도 근무할 수 없는 날에 비행하지 않습니다."
    )
