from dataclasses import dataclass

from ._common import _Scoped


@dataclass(frozen=True)
class EmployeeUnavailabilityCost(_Scoped):
    """Minutes of assigned shifts on the employee's unavailable days. Default: hard, weight 1."""

    name = "employee_unavailability_cost"
    label_en = "Employee unavailability"
    label_ko = "근무 불가일"
    description_en = (
        "Minutes of assigned shifts that fall on a day the employee is unavailable (pinned shifts are not counted). "
        "One unit of cost is one minute; 0 means nobody works on a day they are unavailable."
    )
    description_ko = (
        "직원이 근무할 수 없는 날에 걸친 배정 근무 시간을 분 단위로 더합니다(고정 근무는 세지 않습니다). "
        "1분이 비용 1이며, 0이면 아무도 근무 불가일에 일하지 않습니다."
    )
