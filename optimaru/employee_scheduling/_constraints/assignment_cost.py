from dataclasses import dataclass, field

from ._common import _Scoped


@dataclass(frozen=True)
class AssignmentCost(_Scoped):
    """The money an assignment costs: `shift_costs[employee_name][shift_id]` if given, else `cost_per_hour` *
    hours, else `cost_per_shift`. Default: soft, weight 1.
    """

    name = "assignment_cost"
    in_defaults = False
    label_en = "Assignment cost"
    label_ko = "배정 비용"
    description_en = (
        "Money spent on the roster: per assigned shift, the shift_costs[employee][shift] entry if there is one, "
        "else cost_per_hour times the shift's hours, else cost_per_shift. "
        "One unit of cost is one unit of money; 0 means the roster costs nothing (always so at the default rates of 0)."
    )
    description_ko = (
        "근무를 배정하는 데 드는 금액입니다. 배정된 근무마다 shift_costs[직원][근무] 값이 있으면 그 값을, 없으면 "
        "cost_per_hour에 근무 시간을 곱한 값을, 그것도 없으면 cost_per_shift를 더합니다. 금액 1이 비용 1이며, 0이면 "
        "비용이 들지 않습니다(기본 단가 0이면 늘 0입니다)."
    )
    cost_per_hour: float = 0.0
    cost_per_shift: float = 0.0
    # {employee name: {shift id: cost}}
    shift_costs: dict[str, dict[str, float]] = field(default_factory=dict)
